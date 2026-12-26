// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/deckcontroller.h"

#include "core/convert.h"
#include "core/imageloader.h"
#include "core/keyrenderer.h"

#include <KLocalizedString>

#include <QLoggingCategory>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
using Bridge::text;

Q_LOGGING_CATEGORY(lcKeys, "kachel.keys", QtInfoMsg)

namespace
{
rust::Box<core::Controller> createCore(const DeckDevice &device, const ProfileStore &store, const ActionRegistry &registry)
{
    rust::Vec<core::ProfileData> profiles;
    const auto saved = store.loadAll(device.id());
    for (const Profile &profile : saved) {
        profiles.push_back(Convert::profile(profile));
    }
    const core::Device description{text(device.id()), text(device.name()), device.columns(), device.rows()};
    return core::new_controller(description, text(store.directory()), profiles, Convert::actions(registry), text(i18nc("name of the first profile", "Default")));
}
}

DeckController::DeckController(std::unique_ptr<DeckDevice> device, ProfileStore *store, ActionRegistry *registry, QObject *parent)
    : QObject(parent)
    , m_device(std::move(device))
    , m_registry(registry)
    , m_core(createCore(*m_device, *store, *registry))
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500ms);
    connect(&m_saveTimer, &QTimer::timeout, this, &DeckController::saveNow);

    m_clock.start();
    m_animations.setMaxCost(96 * 1024); // in KiB
    m_frameTimer.setSingleShot(true);
    m_frameTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_frameTimer, &QTimer::timeout, this, &DeckController::showNextFrames);

    m_idleTimer.setSingleShot(true);
    connect(&m_idleTimer, &QTimer::timeout, this, [this] {
        setIdle(true);
    });
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(10s);
    connect(&m_previewTimer, &QTimer::timeout, this, [this] {
        setIdle(false);
        waitForIdle();
    });

    connect(m_device.get(), &DeckDevice::keyChanged, this, &DeckController::handleKey);
    const auto backends = m_registry->backends();
    for (ActionBackend *backend : backends) {
        attach(backend);
    }
    connect(m_registry, &ActionRegistry::backendAdded, this, &DeckController::attach);
    connect(m_registry, &ActionRegistry::backendAboutToBeRemoved, this, [this](ActionBackend *backend) {
        m_core->remove_backend(text(backend->id()));
        run();
    });
    connect(m_registry, &ActionRegistry::changed, this, [this] {
        m_core->set_actions(Convert::actions(*m_registry));
        run();
    });
    run();
}

DeckController::~DeckController()
{
    m_core->close();
    run();
    saveNow();
    if (isAsleep()) {
        m_device->setBrightness(brightness()); // or what the deck shows next could be dark
    }
}

void DeckController::attach(ActionBackend *backend)
{
    connect(backend, &ActionBackend::titleRequested, this, [this](const QString &context, const QString &title, int state) {
        m_core->title_requested(text(context), text(title), state);
        run();
    });
    connect(backend, &ActionBackend::imageRequested, this, [this, backend](const QString &context, const QString &image, int state) {
        const core::ImageTarget target = m_core->image_requested(text(context), state);
        if (target.states.empty()) {
            return;
        }
        // Decoded once here at twice the key size, because the source text can be large.
        const Animation decoded = ImageLoader::loadAnimation(backend->resolveImage(image), m_device->keyPixels() * 2);
        for (const int i : target.states) {
            m_images[context][i] = decoded;
        }
        if (target.key >= 0) {
            draw(target.key);
        }
    });
    connect(backend, &ActionBackend::stateRequested, this, [this](const QString &context, int state) {
        m_core->state_requested(text(context), state);
        run();
    });
    connect(backend, &ActionBackend::settingsRequested, this, [this](const QString &context, const QJsonObject &settings) {
        core::controller_settings_requested(*m_core, text(context), Bridge::json(settings));
        run();
    });
    connect(backend, &ActionBackend::resourcesRequested, this, [this](const QString &context, const QJsonObject &resources) {
        core::controller_resources_requested(*m_core, text(context), Bridge::json(resources));
        run();
    });
    connect(backend, &ActionBackend::viewRequested, this, [this, backend](const QString &context, const QList<ViewKey> &keys) {
        showView(backend, context, keys);
    });
    connect(backend, &ActionBackend::feedbackRequested, this, [this](const QString &context, bool ok) {
        m_core->feedback_requested(text(context), ok);
        run();
    });
}

void DeckController::run()
{
    // Actions may change the deck again before the rest of the list is done.
    const auto effects = m_core->take_effects();
    for (const core::Effect &effect : effects) {
        carryOut(effect);
    }
}

void DeckController::carryOut(const core::Effect &effect)
{
    const auto tell = [this](const core::Event &event, void (ActionBackend::*what)(const ActionEvent &)) {
        if (const auto *entry = event.valid ? m_registry->find(text(event.action)) : nullptr) {
            (entry->backend->*what)(Convert::event(event, this));
        }
    };
    switch (effect.kind) {
    case core::EffectKind::None:
        break;
    case core::EffectKind::Draw:
        draw(effect.value);
        break;
    case core::EffectKind::DrawIfShown:
        if (m_core->is_shown(effect.context)) {
            draw(effect.value);
        }
        break;
    case core::EffectKind::KeyChanged:
        Q_EMIT keyUpdated(effect.value);
        break;
    case core::EffectKind::Appear:
        tell(m_core->take_appearance(effect.context), &ActionBackend::appear);
        break;
    case core::EffectKind::Disappear:
        tell(effect.event, &ActionBackend::disappear);
        break;
    case core::EffectKind::KeyDown:
        tell(effect.event, &ActionBackend::keyDown);
        break;
    case core::EffectKind::KeyUp:
        tell(effect.event, &ActionBackend::keyUp);
        break;
    case core::EffectKind::TitleEdited:
        tell(effect.event, &ActionBackend::titleEdited);
        break;
    case core::EffectKind::SettingsEdited:
        tell(effect.event, &ActionBackend::settingsEdited);
        break;
    case core::EffectKind::ChangeState:
        if (const auto *entry = m_registry->find(text(effect.event.action))) {
            Q_EMIT entry->backend->stateRequested(text(effect.event.context), effect.value);
        }
        break;
    case core::EffectKind::ForgetImages:
        m_images.remove(text(effect.context));
        break;
    case core::EffectKind::EndFeedbackLater:
        QTimer::singleShot(1200ms, this, [this, context = effect.context] {
            m_core->end_feedback(context);
            run();
        });
        break;
    case core::EffectKind::ProceedLater:
        QTimer::singleShot(std::chrono::milliseconds(effect.value), Qt::PreciseTimer, this, [this, id = effect.context] {
            m_core->proceed(id);
            run();
        });
        break;
    case core::EffectKind::ViewKeyDown:
        if (const auto *entry = m_registry->find(text(effect.event.action))) {
            const QString context = text(effect.event.context);
            if (effect.value > 0) {
                if (const QString id = m_view.value(effect.value - 1).first.id; !id.isEmpty()) {
                    entry->backend->viewKeyDown(context, id);
                }
            } else if (!entry->backend->viewBack(context)) {
                closeView();
            }
        }
        break;
    case core::EffectKind::ViewClosed:
        if (const auto *entry = m_registry->find(text(effect.event.action))) {
            entry->backend->viewClosed(text(effect.event.context));
        }
        break;
    case core::EffectKind::ViewChanged:
        Q_EMIT viewChanged();
        break;
    case core::EffectKind::HistoryChanged:
        Q_EMIT historyChanged();
        break;
    case core::EffectKind::ShowScreensaver:
        m_playing.clear(); // starts again when all keys are drawn
        m_frameTimer.stop();
        m_device->setScreenImage(ImageLoader::loadPhoto(text(effect.context), m_device->screenSize()));
        break;
    case core::EffectKind::HideScreensaver:
        m_device->setScreenImage({});
        break;
    case core::EffectKind::SleepChanged:
        Q_EMIT sleepChanged();
        break;
    case core::EffectKind::SetExitPicture:
        m_device->setExitImage(ImageLoader::loadPhoto(text(effect.context), m_device->screenSize()));
        break;
    case core::EffectKind::OptionsChanged:
        Q_EMIT optionsChanged();
        break;
    case core::EffectKind::DeckBrightness:
        m_device->setBrightness(effect.value);
        break;
    case core::EffectKind::Save:
        m_saveTimer.start();
        break;
    case core::EffectKind::PageChanged:
        Q_EMIT pageChanged();
        break;
    case core::EffectKind::StructureChanged:
        Q_EMIT structureChanged();
        break;
    case core::EffectKind::BrightnessChanged:
        Q_EMIT brightnessChanged();
        break;
    }
}

void DeckController::draw(int key)
{
    animate(key);
    if (!m_core->is_asleep()) { // all keys are drawn again when it wakes up
        m_device->setKeyImage(key, render(key, m_device->keyPixels()));
    }
    Q_EMIT keyUpdated(key);
}

void DeckController::showView(ActionBackend *backend, const QString &context, const QList<ViewKey> &keys)
{
    const bool isOpen = m_core->view_owner() == text(context);
    if (!m_core->open_view(text(context), int(keys.size()))) {
        if (find(context)) { // or it belongs to another deck
            backend->viewClosed(context);
        }
        return;
    }
    if (!isOpen) {
        m_view.clear();
    }
    QList<int> changed;
    for (qsizetype i = 0; i < std::max(keys.size(), m_view.size()); ++i) {
        if (const ViewKey key = keys.value(i); key != m_view.value(i).first) {
            changed.append(int(i));
        }
    }
    m_view.resize(keys.size());
    for (const int i : std::as_const(changed)) {
        if (i < keys.size()) {
            m_view[i] = {keys.at(i), ImageLoader::load(backend->resolveImage(keys.at(i).image), m_device->keyPixels() * 2)};
        }
        if (isOpen && i + 1 < m_device->keyCount()) {
            draw(i + 1);
        }
    }
    run();
}

bool DeckController::hasView() const
{
    return !m_core->view_owner().empty();
}

QString DeckController::viewKeyName(int key) const
{
    const int number = m_core->view_key(key);
    return number == 0 ? i18n("Back") : number > 0 ? m_view.value(number - 1).first.name : QString();
}

QString DeckController::viewAction() const
{
    return text(m_core->find(m_core->view_owner()).action);
}

void DeckController::closeView()
{
    m_core->close_view();
    run();
}

void DeckController::tap(int key)
{
    handleKey(key, true);
    handleKey(key, false);
}

const Animation *DeckController::chosenPicture(const QString &reference) const
{
    if (reference.isEmpty() || reference.startsWith("icon:"_L1)) {
        return nullptr; // icons change with the theme
    }
    if (const Animation *known = m_animations.object(reference)) {
        return known;
    }
    const auto loaded = new Animation(ImageLoader::loadAnimation(reference, m_device->keyPixels() * 2));
    qint64 bytes = 1;
    for (const Animation::Frame &frame : std::as_const(loaded->frames)) {
        bytes += frame.image.sizeInBytes();
    }
    const qint64 cost = std::min<qint64>(bytes / 1024 + 1, m_animations.maxCost()); // or it would be refused
    m_animations.insert(reference, loaded, cost);
    return loaded;
}

void DeckController::animate(int key)
{
    const core::Look look = m_core->look(key);
    Animation animation;
    if (look.occupied && !m_core->is_asleep() && !hasView()) {
        const Animation *chosen = chosenPicture(text(look.image));
        animation = chosen && !chosen->frames.isEmpty() ? *chosen : m_images.value(text(look.context)).value(look.state);
    }
    if (!animation.isAnimated()) {
        m_playing.remove(key);
    } else if (Playback &playback = m_playing[key]; playback.animation.frames.size() != animation.frames.size() || playback.animation.image().cacheKey() != animation.image().cacheKey()) {
        playback = {.animation = animation, .frame = 0, .next = m_clock.elapsed() + animation.frames.first().duration};
    }
    waitForFrame();
}

void DeckController::waitForFrame()
{
    const auto next = std::ranges::min_element(m_playing, {}, &Playback::next);
    if (next == m_playing.end()) {
        m_frameTimer.stop();
    } else {
        m_frameTimer.start(int(std::max<qint64>(next->next - m_clock.elapsed(), 0)));
    }
}

void DeckController::showNextFrames()
{
    const qint64 now = m_clock.elapsed();
    QList<int> changed;
    for (auto it = m_playing.begin(); it != m_playing.end(); ++it) {
        if (it->next <= now) {
            it->frame = (it->frame + 1) % it->animation.frames.size();
            // Does not try to catch up after a break.
            it->next = now + it->animation.frames.at(it->frame).duration;
            changed.append(it.key());
        }
    }
    for (const int key : std::as_const(changed)) {
        m_device->setKeyImage(key, render(key, m_device->keyPixels()));
        if (m_watched) {
            Q_EMIT frameShown(key);
        }
    }
    waitForFrame();
}

void DeckController::setWatched(bool watched)
{
    m_watched = watched;
}

QImage DeckController::render(int key, int pixels) const
{
    if (hasView()) {
        const int number = m_core->view_key(key);
        KeyRenderer::Key drawn;
        drawn.pressed = m_core->view_pressed(key);
        drawn.image = number == 0 ? ImageLoader::load(u"icon:tabler-chevron-left"_s, pixels) : m_view.value(number - 1).second;
        return KeyRenderer::render(drawn, pixels);
    }
    return renderPage(key, pixels);
}

QImage DeckController::renderPage(int key, int pixels) const
{
    const core::Look look = m_core->look(key);
    if (!look.occupied) {
        return KeyRenderer::render({}, pixels);
    }
    KeyRenderer::Key drawn;
    drawn.title = text(look.title);
    drawn.style = Convert::style(look.style);
    drawn.overlay = KeyRenderer::Overlay(look.overlay);
    drawn.pressed = look.pressed;
    // The user's choice wins over what the action sends, which wins over the action's default.
    if (const auto playing = m_playing.constFind(key); playing != m_playing.cend()) {
        drawn.image = playing->animation.image(playing->frame);
    } else if (const Animation *chosen = chosenPicture(text(look.image))) {
        drawn.image = chosen->image();
    } else {
        drawn.image = ImageLoader::load(text(look.image), pixels);
    }
    if (drawn.image.isNull()) {
        drawn.image = m_images.value(text(look.context)).value(look.state).image();
    }
    if (const auto *entry = m_registry->find(text(look.action)); entry && drawn.image.isNull()) {
        drawn.image = ImageLoader::load(entry->backend->resolveImage(text(look.default_image)), pixels);
    }
    if (!look.installed && drawn.image.isNull()) {
        drawn.image = ImageLoader::load(u"icon:tabler-help"_s, pixels);
    }
    return KeyRenderer::render(drawn, pixels);
}

void DeckController::handleKey(int key, bool pressed)
{
    qCDebug(lcKeys) << (pressed ? "down" : "up") << key;
    if (pressed) {
        m_previewTimer.stop();
        waitForIdle();
        m_core->press(key);
    } else {
        m_core->release(key);
    }
    run();
}

DeckDevice *DeckController::device() const
{
    return m_device.get();
}

void DeckController::sync() const
{
    const quint64 revision = m_core->revision();
    if (m_revision == revision) {
        return;
    }
    m_revision = revision;
    m_profiles = Convert::profiles(core::controller_profiles(*m_core));
    const auto active = std::ranges::find(m_profiles, text(m_core->profile_id()), &Profile::id);
    m_profile = active - m_profiles.begin();
    m_page = std::ranges::find(active->pages, text(m_core->page_id()), &Page::id) - active->pages.begin();
}

const QList<Profile> &DeckController::profiles() const
{
    sync();
    return m_profiles;
}

const Profile &DeckController::profile() const
{
    sync();
    return m_profiles.at(m_profile);
}

const Page &DeckController::page() const
{
    return profile().pages.at(m_page);
}

const ActionInstance *DeckController::instance(int key) const
{
    const auto &keys = page().keys;
    const auto it = keys.constFind(key);
    return it == keys.cend() ? nullptr : &*it;
}

QString DeckController::createProfile(const QString &name)
{
    const QString id = text(m_core->create_profile(text(name)));
    run();
    return id;
}

bool DeckController::addProfile(const Profile &profile)
{
    const bool added = core::controller_add_profile(*m_core, Convert::profile(profile));
    run();
    return added;
}

QStringList DeckController::importProfiles(const QList<Profile> &profiles)
{
    rust::Vec<core::ProfileData> list;
    for (const Profile &profile : profiles) {
        list.push_back(Convert::profile(profile));
    }
    const QStringList ids = Bridge::list(core::controller_import(*m_core, list));
    run();
    return ids;
}

QString DeckController::exportProfiles(const QStringList &ids, const QString &file) const
{
    try {
        core::controller_export(*m_core, Bridge::list(ids), text(file));
        return {};
    } catch (const rust::Error &problem) {
        return QString::fromUtf8(problem.what());
    }
}

QString DeckController::duplicateProfile(const QString &id, const QString &name)
{
    const QString copy = text(m_core->duplicate_profile(text(id), text(name)));
    run();
    return copy;
}

void DeckController::moveProfile(const QString &id, int position)
{
    m_core->move_profile(text(id), position);
    run();
}

QList<DeletedProfile> DeckController::deletedProfiles() const
{
    QList<DeletedProfile> profiles;
    const auto deleted = m_core->deleted_profiles();
    for (const core::DeletedProfile &profile : deleted) {
        profiles.append({text(profile.id), text(profile.name), QDateTime::fromSecsSinceEpoch(profile.time)});
    }
    return profiles;
}

QString DeckController::restoreProfile(const QString &id)
{
    const QString restored = text(m_core->restore_profile(text(id)));
    run();
    return restored;
}

void DeckController::forgetDeletedProfiles()
{
    m_core->forget_deleted({});
    run();
}

void DeckController::renameProfile(const QString &id, const QString &name)
{
    m_core->rename_profile(text(id), text(name));
    run();
}

void DeckController::setProfileOptions(const QString &id, const ProfileOptions &options)
{
    m_core->set_profile_options(text(id), Convert::options(options));
    run();
}

bool DeckController::removeProfile(const QString &id)
{
    const bool removed = m_core->remove_profile(text(id));
    run();
    return removed;
}

bool DeckController::switchProfile(const QString &id)
{
    const bool known = m_core->switch_profile(text(id));
    run();
    return known;
}

void DeckController::addApp(const QString &profile, const QString &app)
{
    m_core->add_app(text(profile), text(app));
    run();
}

void DeckController::removeApp(const QString &profile, const QString &app)
{
    m_core->remove_app(text(profile), text(app));
    run();
}

void DeckController::followApp(const QStringList &ids)
{
    m_core->follow_app(Bridge::list(ids));
    run();
}

void DeckController::goToPage(const QString &id)
{
    m_core->go_to_page(text(id));
    run();
}

void DeckController::addPage()
{
    m_core->add_page();
    run();
}

void DeckController::removePage(const QString &id)
{
    m_core->remove_page(text(id));
    run();
}

void DeckController::openFolder(const QString &page)
{
    m_core->open_folder(text(page));
    run();
}

void DeckController::leaveFolder()
{
    m_core->leave_folder();
    run();
}

void DeckController::turnPage(int offset)
{
    m_core->turn_page(offset);
    run();
}

bool DeckController::assign(int key, const QString &action)
{
    const bool assigned = m_core->assign(key, text(action));
    run();
    return assigned;
}

bool DeckController::paste(int key, const ActionInstance &source)
{
    const bool pasted = core::controller_paste(*m_core, key, Convert::key(key, source));
    run();
    return pasted;
}

void DeckController::move(int from, int to)
{
    m_core->move_key(from, to);
    run();
}

void DeckController::clear(int key)
{
    m_core->clear(key);
    run();
}

int DeckController::folderSize(int key) const
{
    return m_core->folder_size(key);
}

void DeckController::setAppearance(int key, int state, const KeyAppearance &appearance)
{
    m_core->set_appearance(key, state, Convert::appearance(appearance));
    run();
}

void DeckController::setSettings(int key, const QJsonObject &settings)
{
    if (const ActionInstance *changed = instance(key)) {
        setSettings(QString(changed->context), settings);
    }
}

void DeckController::setSettings(const QString &context, const QJsonObject &settings)
{
    core::controller_set_settings(*m_core, text(context), Bridge::json(settings));
    run();
}

QString DeckController::addStep(const QString &parent, int lane, const QString &action)
{
    const QString context = text(m_core->add_step(text(parent), lane, text(action)));
    run();
    return context;
}

void DeckController::moveStep(const QString &context, int lane, int position)
{
    m_core->move_step(text(context), lane, position);
    run();
}

void DeckController::removeStep(const QString &context)
{
    m_core->remove_step(text(context));
    run();
}

void DeckController::setStepState(const QString &context, int state)
{
    m_core->set_step_state(text(context), state);
    run();
}

bool DeckController::canUndo() const
{
    return m_core->can_undo();
}

bool DeckController::canRedo() const
{
    return m_core->can_redo();
}

void DeckController::undo()
{
    m_core->undo();
    run();
}

void DeckController::redo()
{
    m_core->redo();
    run();
}

QString DeckController::defaultProfile() const
{
    return text(m_core->default_profile());
}

void DeckController::setDefaultProfile(const QString &id)
{
    m_core->set_default_profile(text(id));
    run();
}

std::optional<ActionEvent> DeckController::find(const QString &context)
{
    const core::Event event = m_core->find(text(context));
    return event.valid ? std::optional(Convert::event(event, this)) : std::nullopt;
}

QList<ActionEvent> DeckController::visible()
{
    QList<ActionEvent> events;
    const auto visible = m_core->visible();
    for (const core::Event &event : visible) {
        events.append(Convert::event(event, this));
    }
    return events;
}

int DeckController::brightness() const
{
    return m_core->brightness();
}

void DeckController::setBrightness(int percent)
{
    m_core->set_brightness(percent);
    run();
}

Screensaver DeckController::screensaver() const
{
    const core::Screensaver screensaver = m_core->screensaver();
    return {.minutes = screensaver.minutes, .whenLocked = screensaver.when_locked, .picture = text(screensaver.picture)};
}

void DeckController::setScreensaver(const Screensaver &screensaver)
{
    m_core->set_screensaver({.minutes = screensaver.minutes, .when_locked = screensaver.whenLocked, .picture = text(screensaver.picture)});
    run();
    waitForIdle();
}

QString DeckController::exitPicture() const
{
    return text(m_core->exit_picture());
}

void DeckController::setExitPicture(const QString &path)
{
    m_core->set_exit_picture(text(path));
    run();
}

bool DeckController::isAsleep() const
{
    return m_core->is_asleep();
}

void DeckController::previewScreensaver()
{
    m_previewTimer.start();
    setIdle(true);
}

void DeckController::setAway(bool away)
{
    m_away = away;
    waitForIdle();
    if (!away) {
        m_previewTimer.stop();
        setIdle(false);
    }
}

void DeckController::setIdleMinute(std::chrono::milliseconds length)
{
    m_minute = length;
}

void DeckController::setLocked(bool locked)
{
    m_core->set_locked(locked);
    run();
}

void DeckController::setIdle(bool idle)
{
    m_core->set_idle(idle);
    run();
}

void DeckController::waitForIdle()
{
    const int minutes = m_core->screensaver().minutes;
    if (m_away && minutes > 0) {
        m_idleTimer.start(minutes * m_minute);
    } else {
        m_idleTimer.stop();
    }
}

void DeckController::refresh()
{
    m_core->refresh();
    run();
}

void DeckController::saveNow()
{
    m_saveTimer.stop();
    m_core->save();
}
