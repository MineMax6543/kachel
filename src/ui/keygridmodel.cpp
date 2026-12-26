// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/keygridmodel.h"

#include "core/coreactions.h"
#include "core/deckcontroller.h"

#include <KLocalizedString>

KeyGridModel::KeyGridModel(ActionRegistry *registry, Part part, QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
    , m_part(part)
{
}

int KeyGridModel::slot(int row) const
{
    return m_part == Part::Dials ? DeckSlot::FirstDial + row : row;
}

void KeyGridModel::update(int slot, const QList<int> &roles)
{
    const int row = slot - this->slot(0);
    if (row >= 0 && row < rowCount()) {
        Q_EMIT dataChanged(index(row), index(row), roles);
    }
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
            update(key);
        });
        connect(deck, &DeckController::viewChanged, this, [this] {
            if (rowCount() > 0) {
                Q_EMIT dataChanged(index(0), index(rowCount() - 1));
            }
        });
        connect(deck, &DeckController::frameShown, this, [this](int key) {
            update(key, {ImageRole});
        });
    }
    endResetModel();
    Q_EMIT layoutSizeChanged();
}

int KeyGridModel::columns() const
{
    return !m_deck ? 0 : m_part == Part::Dials ? m_deck->device()->dials() : m_deck->device()->columns();
}

int KeyGridModel::rows() const
{
    return !m_deck ? 0 : m_part == Part::Dials ? 1 : m_deck->device()->rows();
}

int KeyGridModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() || !m_deck ? 0 : columns() * rows();
}

QVariant KeyGridModel::data(const QModelIndex &index, int role) const
{
    if (!m_deck || !checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const int slot = this->slot(index.row());
    // Dials go on while a view covers the keys.
    if (m_part == Part::Keys && m_deck->hasView() && role != ImageRole) {
        const QString name = m_deck->viewKeyName(index.row());
        return role == OccupiedRole ? QVariant(!name.isEmpty()) : role == NameRole ? QVariant(name.isEmpty() ? i18nc("@info a deck key without an action", "Empty key") : name) : QVariant(false);
    }
    const ActionInstance *instance = m_deck->instance(slot);
    switch (role) {
    case ImageRole:
        return m_deck->render(slot, 192);
    case OccupiedRole:
        return instance != nullptr;
    case NameRole: {
        if (!instance) {
            return m_part == Part::Dials ? i18nc("@info a dial without an action", "Empty dial") : i18nc("@info a deck key without an action", "Empty key");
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
        return entry && entry->definition.opensView && m_deck->fitsDeckApps();
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> KeyGridModel::roleNames() const
{
    return {{ImageRole, "image"}, {OccupiedRole, "occupied"}, {NameRole, "name"}, {FolderRole, "isFolder"}, {StepsRole, "hasSteps"}, {ViewRole, "opensView"}};
}
