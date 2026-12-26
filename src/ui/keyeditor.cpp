// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/keyeditor.h"

#include "core/coreactions.h"
#include "core/deckcontroller.h"
#include "core/imageloader.h"

#include <KLocalizedString>

#include <algorithm>

using namespace Qt::StringLiterals;

KeyEditor::KeyEditor(ActionRegistry *registry, ProfileStore *store, QObject *parent)
    : QObject(parent)
    , m_registry(registry)
    , m_store(store)
{
    connect(this, &KeyEditor::changed, this, &KeyEditor::imageChanged);
    connect(registry, &ActionRegistry::changed, this, &KeyEditor::check);
    // Plugins change their keys all the time; the page must only notice when it is another one.
    connect(this, &KeyEditor::changed, this, [this] {
        const ActionInstance *current = instance();
        const auto *entry = current ? m_registry->find(current->action) : nullptr;
        const QString page = entry && entry->backend->hasSettingsPage(entry->definition.uuid) ? current->context : QString();
        if (page != m_settingsPage) {
            m_settingsPage = page;
            Q_EMIT settingsPageChanged();
        }
    });
}

void KeyEditor::setDeck(DeckController *deck)
{
    if (m_deck) {
        m_deck->disconnect(this);
    }
    m_deck = deck;
    if (deck) {
        connect(deck, &DeckController::keyUpdated, this, [this](int key) {
            if (key == m_key) {
                check();
            }
        });
        connect(deck, &DeckController::frameShown, this, [this](int key) {
            if (key == m_key) {
                Q_EMIT imageChanged();
            }
        });
        connect(deck, &DeckController::pageChanged, this, [this] {
            m_state = 0;
            closeSteps();
            check();
        });
    }
    m_key = -1;
    m_state = 0;
    closeSteps();
    Q_EMIT keyChanged();
    Q_EMIT changed();
}

const ActionInstance *KeyEditor::keyInstance() const
{
    return m_deck && m_key >= 0 ? m_deck->instance(m_key) : nullptr;
}

const ActionInstance *KeyEditor::instance() const
{
    const ActionInstance *key = keyInstance();
    if (!key || m_step.isEmpty()) {
        return key;
    }
    const auto step = std::ranges::find(key->steps, m_step, &ActionInstance::context);
    return step == key->steps.end() ? key : &*step;
}

void KeyEditor::check()
{
    const ActionInstance *key = keyInstance();
    if (m_stepsOpen && (!key || CoreActions::lanes(key->action) == 0)) {
        closeSteps();
    } else if (!m_step.isEmpty() && std::ranges::find(key->steps, m_step, &ActionInstance::context) == key->steps.end()) {
        m_step.clear(); // deleted, for example by undoing something
    }
    if (m_stepsOpen) {
        if (const QVariantList lanes = readLanes(); lanes != m_lanes) {
            m_lanes = lanes;
            Q_EMIT lanesChanged();
        }
    }
    Q_EMIT changed();
}

void KeyEditor::closeSteps()
{
    m_step.clear();
    if (m_stepsOpen) {
        m_stepsOpen = false;
        m_lanes.clear();
        Q_EMIT stepsOpenChanged();
        Q_EMIT lanesChanged();
    }
}

bool KeyEditor::hasSteps() const
{
    const ActionInstance *key = keyInstance();
    return key && CoreActions::lanes(key->action) > 0;
}

bool KeyEditor::stepsOpen() const
{
    return m_stepsOpen;
}

void KeyEditor::setStepsOpen(bool open)
{
    if (open == m_stepsOpen || (open && !hasSteps())) {
        return;
    }
    if (open) {
        m_stepsOpen = true;
        Q_EMIT stepsOpenChanged();
    } else {
        closeSteps();
    }
    check();
}

QString KeyEditor::step() const
{
    return m_step;
}

void KeyEditor::setStep(const QString &context)
{
    if (context != m_step && m_stepsOpen) {
        m_step = context;
        check();
    }
}

QVariantList KeyEditor::lanes() const
{
    return m_lanes;
}

QVariantList KeyEditor::readLanes() const
{
    const ActionInstance *key = keyInstance();
    if (!key) {
        return {};
    }
    QList<std::pair<QString, QString>> names;
    if (key->action == CoreActions::KeyLogic) {
        names = {{i18nc("@title what a key does", "Press"), i18n("When you press the key once")},
                 {i18nc("@title what a key does", "Double Press"), i18n("When you press the key twice")},
                 {i18nc("@title what a key does", "Hold"), i18n("When you hold the key")}};
    } else if (key->action == CoreActions::Dial) {
        names = {{i18nc("@title what a dial does", "Turn Left"), i18n("With every notch")},
                 {i18nc("@title what a dial does", "Turn Right"), i18n("With every notch")},
                 {i18nc("@title what a dial does", "Press"), i18n("When you press the dial")},
                 {i18nc("@title what a dial does", "Touch"), i18n("When you touch the strip above it")}};
    } else if (key->action == CoreActions::MultiSwitch) {
        names = {{i18nc("@title what a key does", "First Press"), i18n("With every other press")}, {i18nc("@title what a key does", "Second Press"), i18n("With the presses in between")}};
    } else if (key->action == CoreActions::Random) {
        names = {{i18nc("@title what a key does", "One of These"), i18n("A different one by chance with every press")}};
    } else {
        names = {{i18nc("@title what a key does", "Actions"), i18n("One after the other, from top to bottom")}};
    }
    QVariantList lanes;
    for (int lane = 0; lane < names.size(); ++lane) {
        QVariantList steps;
        for (const ActionInstance &step : key->steps) {
            if (step.lane != lane) {
                continue;
            }
            const auto *entry = m_registry->find(step.action);
            QString name = entry ? entry->definition.name : step.action;
            if (step.action == CoreActions::Delay) {
                const double seconds = step.settings["duration"_L1].toDouble(1000) / 1000;
                name = i18nc("a pause, with its length in seconds", "Wait %1 s", QLocale().toString(seconds, 'g', 6));
            }
            steps.append(QVariantMap{{u"context"_s, step.context}, {u"name"_s, name}, {u"image"_s, picture(step, 64)}, {u"missing"_s, !entry}});
        }
        lanes.append(QVariantMap{{u"name"_s, names.at(lane).first}, {u"hint"_s, names.at(lane).second}, {u"steps"_s, steps}});
    }
    return lanes;
}

QImage KeyEditor::picture(const ActionInstance &instance, int pixels) const
{
    const auto *entry = m_registry->find(instance.action);
    if (!entry) {
        return ImageLoader::load(u"icon:tabler-help"_s, pixels);
    }
    const QImage image = ImageLoader::load(entry->backend->resolveImage(entry->definition.states.value(instance.state).image), pixels);
    return image.isNull() ? ImageLoader::load(entry->backend->resolveImage(entry->definition.icon), pixels) : image;
}

bool KeyEditor::addStep(int lane, const QString &action, int position)
{
    if (!m_stepsOpen) {
        return false;
    }
    const QString context = m_deck->addStep(keyInstance()->context, lane, action);
    if (context.isEmpty()) {
        return false;
    }
    if (position >= 0) {
        m_deck->moveStep(context, lane, position);
    }
    setStep(context);
    return true;
}

void KeyEditor::moveStep(const QString &context, int lane, int position)
{
    if (m_stepsOpen) {
        m_deck->moveStep(context, lane, position);
    }
}

void KeyEditor::removeStep(const QString &context)
{
    if (m_stepsOpen) {
        m_deck->removeStep(context);
    }
}

KeyAppearance KeyEditor::appearance() const
{
    const ActionInstance *current = instance();
    return current ? current->appearance.value(stateIndex()) : KeyAppearance();
}

void KeyEditor::modify(const std::function<void(KeyAppearance &)> &change)
{
    if (instance() && m_step.isEmpty()) {
        KeyAppearance look = appearance();
        change(look);
        m_deck->setAppearance(m_key, stateIndex(), look);
    }
}

int KeyEditor::key() const
{
    return m_key;
}

void KeyEditor::setKey(int key)
{
    if (key != m_key) {
        closeSteps();
        m_key = key;
        const ActionInstance *current = instance();
        m_state = current ? current->state : 0;
        Q_EMIT keyChanged();
        Q_EMIT changed();
    }
}

bool KeyEditor::isDial() const
{
    return DeckSlot::isDial(m_key);
}

QStringList KeyEditor::dialHints() const
{
    return isDial() && keyInstance() && m_step.isEmpty() ? m_deck->dialHints(m_key) : QStringList();
}

bool KeyEditor::occupied() const
{
    return instance() != nullptr;
}

QString KeyEditor::context() const
{
    const ActionInstance *current = instance();
    return current ? current->context : QString();
}

QString KeyEditor::actionName() const
{
    const ActionInstance *current = instance();
    const auto *entry = current ? m_registry->find(current->action) : nullptr;
    return entry ? entry->definition.name : current ? current->action : QString();
}

QString KeyEditor::category() const
{
    const ActionInstance *current = instance();
    const auto *entry = current ? m_registry->find(current->action) : nullptr;
    return entry ? entry->backend->category() : QString();
}

bool KeyEditor::missing() const
{
    const ActionInstance *current = instance();
    return current && !m_registry->find(current->action);
}

bool KeyEditor::isDeckApp() const
{
    const ActionInstance *current = instance();
    const auto *entry = current ? m_registry->find(current->action) : nullptr;
    return entry && entry->definition.opensView;
}

QStringList KeyEditor::stateNames() const
{
    QStringList names;
    if (const ActionInstance *current = instance()) {
        const auto *entry = m_registry->find(current->action);
        for (int i = 0; i < current->appearance.size(); ++i) {
            const QString name = entry && i < entry->definition.states.size() ? entry->definition.states.at(i).name : QString();
            names.append(name.isEmpty() ? i18nc("state of a key, such as on or off", "State %1", i + 1) : name);
        }
    }
    return names;
}

int KeyEditor::stateIndex() const
{
    const ActionInstance *current = instance();
    if (current && !m_step.isEmpty()) {
        return current->state;
    }
    return current ? std::clamp(m_state, 0, int(current->appearance.size()) - 1) : 0;
}

void KeyEditor::setStateIndex(int index)
{
    if (!m_step.isEmpty()) {
        m_deck->setStepState(m_step, index);
    } else if (index != m_state) {
        m_state = index;
        Q_EMIT changed();
    }
}

bool KeyEditor::titleEditable() const
{
    const ActionInstance *current = instance();
    const auto *entry = current ? m_registry->find(current->action) : nullptr;
    return current && (!entry || entry->definition.userTitleEnabled);
}

QString KeyEditor::title() const
{
    return appearance().title;
}

void KeyEditor::setTitle(const QString &title)
{
    modify([&](KeyAppearance &look) {
        look.title = title;
    });
}

bool KeyEditor::titleVisible() const
{
    return appearance().style.visible;
}

void KeyEditor::setTitleVisible(bool visible)
{
    modify([&](KeyAppearance &look) {
        look.style.visible = visible;
    });
}

int KeyEditor::titleAlignment() const
{
    return int(appearance().style.alignment);
}

void KeyEditor::setTitleAlignment(int alignment)
{
    modify([&](KeyAppearance &look) {
        look.style.alignment = TitleStyle::Alignment(std::clamp(alignment, 0, 2));
    });
}

QColor KeyEditor::titleColor() const
{
    return appearance().style.color;
}

void KeyEditor::setTitleColor(const QColor &color)
{
    modify([&](KeyAppearance &look) {
        look.style.color = QColor::fromRgb(color.rgb());
    });
}

int KeyEditor::titleSize() const
{
    return appearance().style.size;
}

void KeyEditor::setTitleSize(int size)
{
    modify([&](KeyAppearance &look) {
        look.style.size = std::clamp(size, 6, 36);
    });
}

bool KeyEditor::titleBold() const
{
    return appearance().style.bold;
}

void KeyEditor::setTitleBold(bool bold)
{
    modify([&](KeyAppearance &look) {
        look.style.bold = bold;
    });
}

bool KeyEditor::titleItalic() const
{
    return appearance().style.italic;
}

void KeyEditor::setTitleItalic(bool italic)
{
    modify([&](KeyAppearance &look) {
        look.style.italic = italic;
    });
}

bool KeyEditor::titleUnderline() const
{
    return appearance().style.underline;
}

void KeyEditor::setTitleUnderline(bool underline)
{
    modify([&](KeyAppearance &look) {
        look.style.underline = underline;
    });
}

QImage KeyEditor::image() const
{
    const ActionInstance *current = instance();
    return !current ? QImage() : m_step.isEmpty() ? (isDial() ? m_deck->render(m_key, 192) : m_deck->renderPage(m_key, 192)) : picture(*current, 192);
}

bool KeyEditor::hasOwnImage() const
{
    return !appearance().image.isEmpty();
}

QVariantMap KeyEditor::settings() const
{
    const ActionInstance *current = instance();
    return current ? current->settings.toVariantMap() : QVariantMap();
}

void KeyEditor::setSettings(const QVariantMap &settings)
{
    if (const ActionInstance *current = instance()) {
        m_deck->setSettings(QString(current->context), QJsonObject::fromVariantMap(settings));
    }
}

QUrl KeyEditor::settingsComponent() const
{
    const ActionInstance *current = instance();
    const auto *entry = current ? m_registry->find(current->action) : nullptr;
    return entry ? entry->backend->settingsComponent(entry->definition.uuid) : QUrl();
}

QString KeyEditor::settingsPage() const
{
    return m_settingsPage;
}

bool KeyEditor::setImageFile(const QUrl &file)
{
    if (!instance() || !m_step.isEmpty() || !file.isLocalFile() || ImageLoader::load(file.toLocalFile(), 16).isNull()) {
        return false;
    }
    const QString stored = m_store->importImage(file.toLocalFile());
    if (stored.isEmpty()) {
        return false;
    }
    modify([&](KeyAppearance &look) {
        look.image = stored;
    });
    return true;
}

bool KeyEditor::setImageData(const QByteArray &data)
{
    if (!instance() || !m_step.isEmpty() || ImageLoader::decode(data, QSize(16, 16)).isNull()) {
        return false;
    }
    // Only so that people recognize the file; the content decides how it is read.
    const QString suffix = data.startsWith("\x89PNG") ? u"png"_s : data.startsWith("GIF8") ? u"gif"_s : data.startsWith("RIFF") ? u"webp"_s : data.startsWith("\xff\xd8") ? u"jpg"_s : u"svg"_s;
    const QString stored = m_store->importImage(data, suffix);
    if (stored.isEmpty()) {
        return false;
    }
    modify([&](KeyAppearance &look) {
        look.image = stored;
    });
    return true;
}

void KeyEditor::setImageIcon(const QString &name)
{
    if (!name.isEmpty()) {
        modify([&](KeyAppearance &look) {
            look.image = u"icon:"_s + name;
        });
    }
}

void KeyEditor::resetImage()
{
    modify([](KeyAppearance &look) {
        look.image.clear();
    });
}
