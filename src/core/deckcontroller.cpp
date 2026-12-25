// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/deckcontroller.h"

#include "core/coreactions.h"
#include "core/imageloader.h"

#include <KLocalizedString>

#include <QLoggingCategory>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcKeys, "kachel.keys", QtInfoMsg)

DeckController::DeckController(std::unique_ptr<DeckDevice> device, ProfileStore *store, ActionRegistry *registry, QObject *parent)
    : QObject(parent)
    , m_device(std::move(device))
    , m_store(store)
    , m_registry(registry)
    , m_settings(store->loadSettings(m_device->id()))
    , m_profiles(store->loadAll(m_device->id()))
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500ms);
    connect(&m_saveTimer, &QTimer::timeout, this, &DeckController::saveNow);

    if (m_profiles.isEmpty()) {
        m_profiles.append(Profile::create(i18nc("name of the first profile", "Default")));
        m_dirtyProfiles.insert(m_profiles.first().id);
    }
    if (std::ranges::find(m_profiles, m_settings.profile, &Profile::id) == m_profiles.end()) {
        m_settings.profile = m_profiles.first().id;
        m_settingsDirty = true;
    }

    connect(m_device.get(), &DeckDevice::keyChanged, this, &DeckController::handleKey);
    const auto backends = m_registry->backends();
    for (ActionBackend *backend : backends) {
        attach(backend);
    }
    connect(m_registry, &ActionRegistry::backendAdded, this, &DeckController::attach);
    connect(m_registry, &ActionRegistry::backendAboutToBeRemoved, this, [this](ActionBackend *backend) {
        const auto keys = currentPage().keys;
        for (auto it = keys.begin(); it != keys.end(); ++it) {
            const auto *entry = m_registry->find(it->action);
            if (entry && entry->backend == backend) {
                disappear(it.key());
            }
        }
        // What a removed plugin drew must not stay on its keys.
        m_dynamic.removeIf([this, backend](const auto &drawn) {
            const Location location = locate(drawn.key());
            const auto *entry = location.page ? m_registry->find(location.page->keys[location.key].action) : nullptr;
            return !entry || entry->backend == backend;
        });
    });
    addMissingStates();
    connect(m_registry, &ActionRegistry::changed, this, [this] {
        addMissingStates();
        const auto keys = currentPage().keys.keys();
        for (const int key : keys) {
            appear(key);
            update(key);
        }
    });

    m_device->setBrightness(m_settings.brightness);
    showPage(current().pageOrder().first());
    if (m_settingsDirty || !m_dirtyProfiles.isEmpty()) {
        m_saveTimer.start();
    }
}

DeckController::~DeckController()
{
    hidePage();
    saveNow();
}

DeckDevice *DeckController::device() const
{
    return m_device.get();
}

const QList<Profile> &DeckController::profiles() const
{
    return m_profiles;
}

const Profile &DeckController::profile() const
{
    return const_cast<DeckController *>(this)->current();
}

Profile &DeckController::current()
{
    return *std::ranges::find(m_profiles, m_settings.profile, &Profile::id);
}

const Page &DeckController::page() const
{
    return const_cast<DeckController *>(this)->currentPage();
}

Page &DeckController::currentPage()
{
    return *current().page(m_page);
}

QString DeckController::createProfile(const QString &name)
{
    const Profile profile = Profile::create(name);
    m_profiles.append(profile);
    m_dirtyProfiles.insert(profile.id);
    m_saveTimer.start();
    switchProfile(profile.id);
    return profile.id;
}

bool DeckController::addProfile(const Profile &profile)
{
    if (std::ranges::find(m_profiles, profile.id, &Profile::id) != m_profiles.end()) {
        return false;
    }
    m_profiles.append(profile);
    addMissingStates();
    m_dirtyProfiles.insert(profile.id);
    m_saveTimer.start();
    Q_EMIT structureChanged();
    return true;
}

void DeckController::renameProfile(const QString &id, const QString &name)
{
    const auto it = std::ranges::find(m_profiles, id, &Profile::id);
    if (it == m_profiles.end() || name.trimmed().isEmpty()) {
        return;
    }
    it->name = name.trimmed();
    m_dirtyProfiles.insert(id);
    m_saveTimer.start();
    Q_EMIT structureChanged();
}

bool DeckController::removeProfile(const QString &id)
{
    const auto it = std::ranges::find(m_profiles, id, &Profile::id);
    if (it == m_profiles.end() || m_profiles.size() < 2) {
        return false;
    }
    if (id == m_settings.profile) {
        const auto other = std::ranges::find_if(m_profiles, [&id](const Profile &profile) {
            return profile.id != id;
        });
        switchProfile(other->id);
    }
    m_profiles.removeIf([&id](const Profile &profile) {
        return profile.id == id;
    });
    m_dirtyProfiles.remove(id);
    m_store->remove(m_device->id(), id);
    Q_EMIT structureChanged();
    return true;
}

bool DeckController::switchProfile(const QString &id)
{
    const auto it = std::ranges::find(m_profiles, id, &Profile::id);
    if (it == m_profiles.end()) {
        return false;
    }
    showProfile(id);
    return true;
}

void DeckController::showProfile(const QString &id)
{
    if (id == m_settings.profile) {
        return;
    }
    hidePage();
    if (current().apps.isEmpty()) {
        m_home = m_settings.profile;
    }
    m_settings.profile = id;
    m_settingsDirty = true;
    m_saveTimer.start();
    showPage(current().pageOrder().first());
    Q_EMIT structureChanged();
}

QString DeckController::homeProfile() const
{
    const auto unlinked = [](const Profile &profile) {
        return profile.apps.isEmpty();
    };
    if (unlinked(profile())) {
        return profile().id;
    }
    const auto home = std::ranges::find(m_profiles, m_home, &Profile::id);
    if (home != m_profiles.end() && unlinked(*home)) {
        return m_home;
    }
    const auto first = std::ranges::find_if(m_profiles, unlinked);
    return first == m_profiles.end() ? QString() : first->id;
}

void DeckController::addApp(const QString &app)
{
    for (Profile &profile : m_profiles) {
        if (profile.apps.removeAll(app) > 0) {
            m_dirtyProfiles.insert(profile.id);
        }
    }
    current().apps.append(app);
    markDirty();
    Q_EMIT structureChanged();
}

void DeckController::removeApp(const QString &app)
{
    if (current().apps.removeAll(app) > 0) {
        markDirty();
        Q_EMIT structureChanged();
    }
}

void DeckController::followApp(const QStringList &ids)
{
    const auto linked = std::ranges::find_if(m_profiles, [&ids](const Profile &profile) {
        return std::ranges::any_of(profile.apps, [&ids](const QString &app) {
            return ids.contains(app, Qt::CaseInsensitive);
        });
    });
    if (linked != m_profiles.end()) {
        showProfile(linked->id);
    } else if (const QString home = homeProfile(); !home.isEmpty()) {
        showProfile(home);
    }
}

void DeckController::goToPage(const QString &id)
{
    if (id != m_page && current().page(id)) {
        hidePage();
        showPage(id);
    }
}

void DeckController::addPage()
{
    const Page page = Page::create();
    current().pages.append(page);
    markDirty();
    goToPage(page.id);
    Q_EMIT structureChanged();
}

void DeckController::removePage(const QString &id)
{
    const Page *page = current().page(id);
    if (!page) {
        return;
    }
    const QStringList order = current().pageOrder();
    const qsizetype index = std::max<qsizetype>(order.indexOf(id), 0);
    const QString parent = page->parent;
    hidePage();
    current().removePage(id);
    markDirty();
    const QStringList remaining = current().pageOrder();
    // The shown page may have been the removed one or a folder below it.
    if (!current().page(m_page)) {
        m_page = current().page(parent) ? parent : remaining.at(std::min(index, remaining.size() - 1));
    }
    showPage(m_page);
    Q_EMIT structureChanged();
}

void DeckController::openFolder(const QString &page)
{
    if (const Page *folder = current().page(page); folder && folder->isFolder()) {
        goToPage(page);
    }
}

void DeckController::leaveFolder()
{
    if (page().isFolder()) {
        const QString parent = page().parent;
        goToPage(current().page(parent) ? parent : current().pageOrder().first());
    }
}

void DeckController::turnPage(int offset)
{
    const QStringList order = current().pageOrder();
    const qsizetype index = order.indexOf(m_page);
    if (index >= 0) {
        const qsizetype count = order.size();
        goToPage(order.at(((index + offset) % count + count) % count));
    }
}

const ActionInstance *DeckController::instance(int key) const
{
    const auto &keys = page().keys;
    const auto it = keys.constFind(key);
    return it == keys.cend() ? nullptr : &*it;
}

bool DeckController::assign(int key, const QString &action)
{
    const ActionRegistry::Entry *entry = m_registry->find(action);
    if (!entry || key < 0 || key >= m_device->keyCount()) {
        return false;
    }
    ActionInstance instance = ActionInstance::create(entry->definition);
    clear(key);
    if (action == CoreActions::Folder) {
        Page folder = Page::create(m_page);
        if (const auto *back = m_registry->find(CoreActions::Back)) {
            folder.keys.insert(0, ActionInstance::create(back->definition));
        }
        instance.settings.insert(CoreActions::FolderPage, folder.id);
        current().pages.append(folder);
    }
    currentPage().keys.insert(key, instance);
    markDirty();
    appear(key);
    update(key);
    return true;
}

bool DeckController::paste(int key, const ActionInstance &source)
{
    if (key < 0 || key >= m_device->keyCount() || source.action == CoreActions::Folder) {
        return false;
    }
    clear(key);
    ActionInstance copy = source;
    copy.context = createId();
    currentPage().keys.insert(key, copy);
    markDirty();
    appear(key);
    update(key);
    return true;
}

void DeckController::move(int from, int to)
{
    const int count = m_device->keyCount();
    if (from == to || from < 0 || to < 0 || from >= count || to >= count || !instance(from)) {
        return;
    }
    disappear(from);
    disappear(to);
    auto &keys = currentPage().keys;
    const ActionInstance moved = keys.take(from);
    if (keys.contains(to)) {
        keys.insert(from, keys.take(to));
    }
    keys.insert(to, moved);
    markDirty();
    for (const int key : {from, to}) {
        appear(key);
        update(key);
    }
}

void DeckController::clear(int key)
{
    const ActionInstance *existing = instance(key);
    if (!existing) {
        return;
    }
    disappear(key);
    if (existing->action == CoreActions::Folder) {
        const QString folder = existing->settings[CoreActions::FolderPage].toString();
        // Only what lies below this page may go with the key.
        if (const Page *child = current().page(folder); child && child->parent == m_page) {
            current().removePage(folder);
        }
    }
    const ActionInstance removed = currentPage().keys.take(key);
    m_dynamic.remove(removed.context);
    m_overlays.remove(removed.context);
    markDirty();
    update(key);
}

int DeckController::folderSize(int key) const
{
    const ActionInstance *folder = instance(key);
    if (!folder || folder->action != CoreActions::Folder) {
        return 0;
    }
    int size = 0;
    QStringList pending{folder->settings[CoreActions::FolderPage].toString()};
    while (!pending.isEmpty()) {
        const QString id = pending.takeFirst();
        for (const Page &page : profile().pages) {
            if (page.id == id) {
                size += int(std::ranges::count_if(page.keys, [](const ActionInstance &instance) {
                    return instance.action != CoreActions::Back;
                }));
            } else if (page.parent == id) {
                pending.append(page.id);
            }
        }
    }
    return size;
}

void DeckController::setAppearance(int key, int state, const KeyAppearance &appearance)
{
    const auto it = currentPage().keys.find(key);
    if (it == currentPage().keys.end() || state < 0 || state >= it->appearance.size() || it->appearance[state] == appearance) {
        return;
    }
    const KeyAppearance before = std::exchange(it->appearance[state], appearance);
    markDirty();
    update(key);
    if (state == it->state && (before.title != appearance.title || before.style != appearance.style)) {
        if (const auto *entry = m_registry->find(it->action)) {
            entry->backend->titleEdited(event(key, *it));
        }
    }
}

void DeckController::setSettings(int key, const QJsonObject &settings)
{
    const auto it = currentPage().keys.find(key);
    if (it == currentPage().keys.end() || it->settings == settings) {
        return;
    }
    it->settings = settings;
    markDirty();
    if (const auto *entry = m_registry->find(it->action)) {
        entry->backend->settingsEdited(event(key, *it));
    }
    Q_EMIT keyUpdated(key);
}

QImage DeckController::render(int key, int pixels) const
{
    const ActionInstance *instance = this->instance(key);
    if (!instance) {
        return KeyRenderer::render({}, pixels);
    }
    const KeyAppearance &chosen = instance->currentAppearance();
    const ActionRegistry::Entry *entry = m_registry->find(instance->action);
    const auto dynamicStates = m_dynamic.value(instance->context);
    const Dynamic dynamic = dynamicStates.value(instance->state);

    // The user's choice wins over what the action sends, which wins over the action's default.
    KeyRenderer::Key look;
    look.style = chosen.style;
    look.title = chosen.title.isEmpty() ? dynamic.title : chosen.title;
    look.image = ImageLoader::load(chosen.image, pixels);
    if (look.image.isNull()) {
        look.image = dynamic.image;
    }
    if (entry && !entry->definition.states.isEmpty()) {
        const auto &states = entry->definition.states;
        const StateDefinition &state = states.at(std::clamp<qsizetype>(instance->state, 0, states.size() - 1));
        if (look.title.isEmpty()) {
            look.title = state.title;
        }
        if (look.image.isNull()) {
            look.image = ImageLoader::load(entry->backend->resolveImage(state.image), pixels);
        }
    }
    if (!entry && look.image.isNull()) {
        look.image = ImageLoader::load(u"icon:dialog-question"_s, pixels);
    }
    look.overlay = m_overlays.value(instance->context, KeyRenderer::Overlay::None);
    look.pressed = m_pressed.value(key) == instance->context;
    return KeyRenderer::render(look, pixels);
}

int DeckController::brightness() const
{
    return m_settings.brightness;
}

void DeckController::setBrightness(int percent)
{
    const int value = std::clamp(percent, 0, 100);
    if (value != m_settings.brightness) {
        m_settings.brightness = value;
        m_settingsDirty = true;
        m_saveTimer.start();
        m_device->setBrightness(value);
        Q_EMIT brightnessChanged();
    }
}

void DeckController::refresh()
{
    m_device->setBrightness(m_settings.brightness);
    for (int key = 0; key < m_device->keyCount(); ++key) {
        update(key);
    }
}

void DeckController::saveNow()
{
    m_saveTimer.stop();
    const auto dirty = std::exchange(m_dirtyProfiles, {});
    for (const Profile &profile : std::as_const(m_profiles)) {
        if (dirty.contains(profile.id) && !m_store->save(m_device->id(), profile)) {
            m_dirtyProfiles.insert(profile.id); // tried again with the next change
        }
    }
    if (m_settingsDirty) {
        DeckSettings settings = m_settings;
        if (const QString home = homeProfile(); !home.isEmpty()) {
            settings.profile = home; // the next start begins without an app in front
        }
        m_settingsDirty = !m_store->saveSettings(m_device->id(), settings);
    }
}

void DeckController::markDirty()
{
    m_dirtyProfiles.insert(m_settings.profile);
    m_saveTimer.start();
}

void DeckController::markDirty(const QString &page)
{
    for (const Profile &profile : std::as_const(m_profiles)) {
        if (profile.page(page)) {
            m_dirtyProfiles.insert(profile.id);
        }
    }
    m_saveTimer.start();
}

DeckController::Location DeckController::locate(const QString &context)
{
    // Actions may change keys on pages and profiles that are not shown.
    for (Profile &profile : m_profiles) {
        for (Page &page : profile.pages) {
            for (auto it = page.keys.begin(); it != page.keys.end(); ++it) {
                if (it->context == context) {
                    return {&page, it.key()};
                }
            }
        }
    }
    return {};
}

bool DeckController::isShown(const Location &location) const
{
    return location.page && location.page->id == m_page;
}

ActionEvent DeckController::event(int key, const ActionInstance &instance)
{
    const int columns = m_device->columns();
    const KeyAppearance &look = instance.currentAppearance();
    return {
        .context = instance.context,
        .action = instance.action,
        .device = m_device->id(),
        .column = key % columns,
        .row = key / columns,
        .state = instance.state,
        .settings = instance.settings,
        .resources = instance.resources,
        .title = look.title,
        .style = look.style,
        .deck = this,
    };
}

std::optional<ActionEvent> DeckController::find(const QString &context)
{
    const Location location = locate(context);
    if (!location.page) {
        return std::nullopt;
    }
    return event(location.key, location.page->keys[location.key]);
}

QList<ActionEvent> DeckController::visible()
{
    QList<ActionEvent> events;
    const auto &keys = currentPage().keys;
    for (auto it = keys.begin(); it != keys.end(); ++it) {
        if (m_appeared.contains(it->context)) {
            events.append(event(it.key(), *it));
        }
    }
    return events;
}

void DeckController::addMissingStates()
{
    // An update of a plugin can bring more states than its keys were created with.
    for (Profile &profile : m_profiles) {
        for (Page &page : profile.pages) {
            for (ActionInstance &instance : page.keys) {
                if (const auto *entry = m_registry->find(instance.action)) {
                    const auto &states = entry->definition.states;
                    for (qsizetype i = instance.appearance.size(); i < states.size(); ++i) {
                        instance.appearance.append({{}, {}, TitleStyle::fromDefinition(states[i])});
                    }
                }
            }
        }
    }
}

void DeckController::appear(int key)
{
    const ActionInstance *instance = this->instance(key);
    if (!instance || m_appeared.contains(instance->context)) {
        return;
    }
    if (const auto *entry = m_registry->find(instance->action)) {
        m_appeared.insert(instance->context);
        entry->backend->appear(event(key, *instance));
    }
}

void DeckController::disappear(int key)
{
    const ActionInstance *instance = this->instance(key);
    if (!instance || !m_appeared.remove(instance->context)) {
        return;
    }
    if (const auto *entry = m_registry->find(instance->action)) {
        entry->backend->disappear(event(key, *instance));
    }
}

void DeckController::hidePage()
{
    const auto keys = currentPage().keys.keys();
    for (const int key : keys) {
        disappear(key);
    }
}

void DeckController::showPage(const QString &id)
{
    m_page = id;
    const auto keys = currentPage().keys.keys();
    for (const int key : keys) {
        appear(key);
    }
    for (int key = 0; key < m_device->keyCount(); ++key) {
        update(key);
    }
    Q_EMIT pageChanged();
}

void DeckController::handleKey(int key, bool pressed)
{
    qCDebug(lcKeys) << (pressed ? "down" : "up") << key;
    if (pressed) {
        const ActionInstance *instance = this->instance(key);
        if (!instance) {
            return;
        }
        m_pressed.insert(key, instance->context);
        update(key);
        if (const auto *entry = m_registry->find(instance->action)) {
            entry->backend->keyDown(event(key, *instance)); // may change the page
        }
        return;
    }

    // The release belongs to the action that got the press, even if the page changed since.
    const QString context = m_pressed.take(key);
    if (context.isEmpty()) {
        return;
    }
    const Location location = locate(context);
    if (!location.page) {
        return;
    }
    const ActionInstance instance = location.page->keys.value(location.key);
    if (const auto *entry = m_registry->find(instance.action)) {
        entry->backend->keyUp(event(location.key, instance));
        if (entry->definition.automaticStates && entry->definition.states.size() == 2) {
            Q_EMIT entry->backend->stateRequested(context, instance.state == 0 ? 1 : 0);
        }
    }
    if (isShown(locate(context))) {
        update(key);
    }
}

void DeckController::attach(ActionBackend *backend)
{
    const auto states = [](const ActionInstance &instance, int state) {
        QList<int> all;
        for (int i = 0; i < instance.appearance.size(); ++i) {
            if (state < 0 || state == i) {
                all.append(i);
            }
        }
        return all;
    };
    connect(backend, &ActionBackend::titleRequested, this, [this, states](const QString &context, const QString &title, int state) {
        const Location location = locate(context);
        if (!location.page) {
            return;
        }
        for (const int i : states(location.page->keys[location.key], state)) {
            m_dynamic[context][i].title = title;
        }
        if (isShown(location)) {
            update(location.key);
        }
    });
    connect(backend, &ActionBackend::imageRequested, this, [this, backend, states](const QString &context, const QString &image, int state) {
        const Location location = locate(context);
        if (!location.page) {
            return;
        }
        // Decoded once here at twice the key size, because the source text can be large.
        const QImage decoded = ImageLoader::load(backend->resolveImage(image), m_device->keyPixels() * 2);
        for (const int i : states(location.page->keys[location.key], state)) {
            m_dynamic[context][i].image = decoded;
        }
        if (isShown(location)) {
            update(location.key);
        }
    });
    connect(backend, &ActionBackend::stateRequested, this, [this](const QString &context, int state) {
        const Location location = locate(context);
        if (!location.page) {
            return;
        }
        ActionInstance &instance = location.page->keys[location.key];
        if (state < 0 || state >= instance.appearance.size() || state == instance.state) {
            return;
        }
        instance.state = state;
        markDirty(location.page->id);
        if (isShown(location)) {
            update(location.key);
        }
    });
    connect(backend, &ActionBackend::settingsRequested, this, [this](const QString &context, const QJsonObject &settings) {
        const Location location = locate(context);
        if (!location.page) {
            return;
        }
        location.page->keys[location.key].settings = settings;
        markDirty(location.page->id);
        if (isShown(location)) {
            Q_EMIT keyUpdated(location.key);
        }
    });
    connect(backend, &ActionBackend::resourcesRequested, this, [this](const QString &context, const QJsonObject &resources) {
        if (const Location location = locate(context); location.page) {
            location.page->keys[location.key].resources = resources;
            markDirty(location.page->id);
        }
    });
    connect(backend, &ActionBackend::feedbackRequested, this, [this](const QString &context, bool ok) {
        const Location location = locate(context);
        if (!isShown(location)) {
            return;
        }
        m_overlays.insert(context, ok ? KeyRenderer::Overlay::Ok : KeyRenderer::Overlay::Alert);
        update(location.key);
        QTimer::singleShot(1200ms, this, [this, context] {
            m_overlays.remove(context);
            if (const Location location = locate(context); isShown(location)) {
                update(location.key);
            }
        });
    });
}

void DeckController::update(int key)
{
    m_device->setKeyImage(key, render(key, m_device->keyPixels()));
    Q_EMIT keyUpdated(key);
}
