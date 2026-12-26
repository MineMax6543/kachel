// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/keygridmodel.h"

#include "core/coreactions.h"
#include "core/deckcontroller.h"

#include <KLocalizedString>

KeyGridModel::KeyGridModel(ActionRegistry *registry, QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
{
}

void KeyGridModel::setDeck(DeckController *deck)
{
    beginResetModel();
    if (m_deck) {
        m_deck->disconnect(this);
    }
    m_deck = deck;
    if (deck) {
        connect(deck, &DeckController::keyUpdated, this, [this](int key) {
            Q_EMIT dataChanged(index(key), index(key));
        });
        connect(deck, &DeckController::viewChanged, this, [this] {
            Q_EMIT dataChanged(index(0), index(rowCount() - 1));
        });
        connect(deck, &DeckController::frameShown, this, [this](int key) {
            Q_EMIT dataChanged(index(key), index(key), {ImageRole});
        });
    }
    endResetModel();
    Q_EMIT layoutSizeChanged();
}

int KeyGridModel::columns() const
{
    return m_deck ? m_deck->device()->columns() : 0;
}

int KeyGridModel::rows() const
{
    return m_deck ? m_deck->device()->rows() : 0;
}

int KeyGridModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !m_deck ? 0 : m_deck->device()->keyCount();
}

QVariant KeyGridModel::data(const QModelIndex &index, int role) const
{
    if (!m_deck || !checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    if (m_deck->hasView() && role != ImageRole) {
        const QString name = m_deck->viewKeyName(index.row());
        return role == OccupiedRole ? QVariant(!name.isEmpty()) : role == NameRole ? QVariant(name.isEmpty() ? i18nc("@info a deck key without an action", "Empty key") : name) : QVariant(false);
    }
    const ActionInstance *instance = m_deck->instance(index.row());
    switch (role) {
    case ImageRole:
        return m_deck->render(index.row(), 192);
    case OccupiedRole:
        return instance != nullptr;
    case NameRole: {
        if (!instance) {
            return i18nc("@info a deck key without an action", "Empty key");
        }
        const auto *entry = m_registry->find(instance->action);
        return entry ? entry->definition.name : i18n("Missing plugin");
    }
    case FolderRole:
        return instance && instance->action == CoreActions::Folder;
    case StepsRole:
        return instance && CoreActions::lanes(instance->action) > 0;
    case ViewRole: {
        const auto *entry = instance ? m_registry->find(instance->action) : nullptr;
        return entry && entry->definition.opensView;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> KeyGridModel::roleNames() const
{
    return {{ImageRole, "image"}, {OccupiedRole, "occupied"}, {NameRole, "name"}, {FolderRole, "isFolder"}, {StepsRole, "hasSteps"}, {ViewRole, "opensView"}};
}
