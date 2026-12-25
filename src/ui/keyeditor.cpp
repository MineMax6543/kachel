// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/keyeditor.h"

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
    connect(registry, &ActionRegistry::changed, this, &KeyEditor::changed);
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
                Q_EMIT changed();
            }
        });
        connect(deck, &DeckController::pageChanged, this, [this] {
            m_state = 0;
            Q_EMIT changed();
        });
    }
    m_key = -1;
    m_state = 0;
    Q_EMIT keyChanged();
    Q_EMIT changed();
}

const ActionInstance *KeyEditor::instance() const
{
    return m_deck && m_key >= 0 ? m_deck->instance(m_key) : nullptr;
}

KeyAppearance KeyEditor::appearance() const
{
    const ActionInstance *current = instance();
    return current ? current->appearance.value(stateIndex()) : KeyAppearance();
}

void KeyEditor::modify(const std::function<void(KeyAppearance &)> &change)
{
    if (instance()) {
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
        m_key = key;
        const ActionInstance *current = instance();
        m_state = current ? current->state : 0;
        Q_EMIT keyChanged();
        Q_EMIT changed();
    }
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
    return current ? std::clamp(m_state, 0, int(current->appearance.size()) - 1) : 0;
}

void KeyEditor::setStateIndex(int index)
{
    if (index != m_state) {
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
    return instance() ? m_deck->render(m_key, 192) : QImage();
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
    if (instance()) {
        m_deck->setSettings(m_key, QJsonObject::fromVariantMap(settings));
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
    if (!instance() || !file.isLocalFile() || ImageLoader::load(file.toLocalFile(), 16).isNull()) {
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
