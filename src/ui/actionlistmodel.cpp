// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/actionlistmodel.h"

#include "core/actionregistry.h"
#include "core/imageloader.h"

#include <algorithm>

ActionListModel::ActionListModel(ActionRegistry *registry, QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
{
    const auto rebuild = [this] {
        beginResetModel();
        m_rows.clear();
        const auto &entries = m_registry->entries();
        for (int i = 0; i < entries.size(); ++i) {
            if (entries[i].definition.visible && entries[i].definition.supportsKeys) {
                m_rows.append(i);
            }
        }
        endResetModel();
    };
    connect(registry, &ActionRegistry::changed, this, rebuild);
    rebuild();
}

int ActionListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant ActionListModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const ActionRegistry::Entry &entry = m_registry->entries().at(m_rows.at(index.row()));
    switch (role) {
    case UuidRole:
        return entry.definition.uuid;
    case Qt::DisplayRole:
    case NameRole:
        return entry.definition.name;
    case TooltipRole:
        return entry.definition.tooltip;
    case CategoryRole:
        return entry.backend->category();
    case ImageRole:
        return ImageLoader::load(entry.backend->resolveImage(entry.definition.icon), 64);
    default:
        return {};
    }
}

QHash<int, QByteArray> ActionListModel::roleNames() const
{
    return {{UuidRole, "uuid"}, {NameRole, "name"}, {TooltipRole, "tooltip"}, {CategoryRole, "category"}, {ImageRole, "image"}};
}

ActionFilterModel::ActionFilterModel(ActionRegistry *registry, QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setSourceModel(new ActionListModel(registry, this));
}

QString ActionFilterModel::filterText() const
{
    return m_text;
}

void ActionFilterModel::setFilterText(const QString &text)
{
    if (text != m_text) {
        beginFilterChange();
        m_text = text;
        endFilterChange();
        Q_EMIT filterTextChanged();
    }
}

bool ActionFilterModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    const QModelIndex index = sourceModel()->index(row, 0, parent);
    const QString haystack = index.data(ActionListModel::NameRole).toString() + u' ' + index.data(ActionListModel::CategoryRole).toString();
    const auto words = QStringView(m_text).split(u' ', Qt::SkipEmptyParts);
    return std::ranges::all_of(words, [&haystack](QStringView word) {
        return haystack.contains(word, Qt::CaseInsensitive);
    });
}
