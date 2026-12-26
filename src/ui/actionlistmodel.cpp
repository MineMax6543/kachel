// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/actionlistmodel.h"

#include "core/actionregistry.h"
#include "core/imageloader.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
KConfigGroup state()
{
    return KSharedConfig::openStateConfig(u"kachelstaterc"_s)->group(u"ActionList"_s);
}
}

ActionListModel::ActionListModel(ActionRegistry *registry, QObject *parent)
    : QAbstractListModel(parent)
    , m_registry(registry)
{
    const QStringList expanded = state().readEntry("Expanded", QStringList());
    m_expanded = QSet(expanded.begin(), expanded.end());
    connect(registry, &ActionRegistry::changed, this, &ActionListModel::rebuild);
    // Shows what a new plugin offers.
    connect(registry, &ActionRegistry::backendAdded, this, [this](const ActionBackend *backend) {
        m_expanded.insert(backend->id());
        rebuild();
    });
    rebuild();
}

void ActionListModel::rebuild()
{
    const auto words = QStringView(m_text).split(u' ', Qt::SkipEmptyParts);
    const auto matches = [&words](const ActionRegistry::Entry &entry) {
        const QString haystack = entry.definition.name + u' ' + entry.backend->category() + (entry.definition.opensView ? u' ' + i18nc("@label:tag for an action that runs on the Stream Deck itself, keep it short", "Deck App") : QString());
        return std::ranges::all_of(words, [&haystack](QStringView word) {
            return haystack.contains(word, Qt::CaseInsensitive);
        });
    };

    beginResetModel();
    m_groups.clear();
    m_rows.clear();
    const auto &entries = m_registry->entries();
    for (int i = 0; i < entries.size(); ++i) {
        const ActionRegistry::Entry &entry = entries[i];
        if (!entry.definition.visible || !(m_forDials ? entry.definition.supportsDials : entry.definition.supportsKeys) || !matches(entry)) {
            continue;
        }
        if (m_groups.isEmpty() || m_groups.last().backend != entry.backend) {
            m_groups.append(Group{entry.backend, {}});
        }
        m_groups.last().entries.append(i);
    }
    for (qsizetype i = 0; i < m_groups.size(); ++i) {
        m_rows.append(Row{i, -1});
        if (isExpanded(m_groups[i])) {
            for (const int entry : std::as_const(m_groups[i].entries)) {
                m_rows.append(Row{i, entry});
            }
        }
    }
    endResetModel();
}

bool ActionListModel::isExpanded(const Group &group) const
{
    return !m_text.isEmpty() || m_expanded.contains(group.backend->id());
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
    const Row &row = m_rows.at(index.row());
    const Group &group = m_groups.at(row.group);
    const bool isCategory = row.entry < 0;
    switch (role) {
    case GroupRole:
        return group.backend->id();
    case IsCategoryRole:
        return isCategory;
    case ExpandedRole:
        return isExpanded(group);
    case DeckAppRole:
        return !isCategory && m_registry->entries().at(row.entry).definition.opensView;
    default:
        break;
    }
    if (isCategory) {
        switch (role) {
        case Qt::DisplayRole:
        case NameRole:
            return group.backend->category();
        case ImageRole:
            return ImageLoader::load(group.backend->categoryIcon(), 64);
        default:
            return QString();
        }
    }
    const ActionRegistry::Entry &entry = m_registry->entries().at(row.entry);
    switch (role) {
    case UuidRole:
        return entry.definition.uuid;
    case Qt::DisplayRole:
    case NameRole:
        return entry.definition.name;
    case TooltipRole:
        return entry.definition.tooltip;
    case ImageRole:
        return ImageLoader::load(entry.backend->resolveImage(entry.definition.icon), 64);
    default:
        return {};
    }
}

QHash<int, QByteArray> ActionListModel::roleNames() const
{
    return {
        {GroupRole, "group"},
        {IsCategoryRole, "isCategory"},
        {ExpandedRole, "expanded"},
        {UuidRole, "uuid"},
        {NameRole, "name"},
        {TooltipRole, "tooltip"},
        {ImageRole, "image"},
        {DeckAppRole, "isDeckApp"},
    };
}

QString ActionListModel::filterText() const
{
    return m_text;
}

void ActionListModel::setFilterText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        rebuild();
        Q_EMIT filterTextChanged();
    }
}

void ActionListModel::setForDials(bool dials)
{
    if (dials != m_forDials) {
        m_forDials = dials;
        rebuild();
    }
}

void ActionListModel::toggle(const QString &group)
{
    if (!m_text.isEmpty()) {
        return; // a search always shows what it found
    }
    setExpanded(group, !m_expanded.contains(group));
    KConfigGroup config = state();
    config.writeEntry("Expanded", QStringList(m_expanded.begin(), m_expanded.end()));
    config.syncNow();
}

void ActionListModel::setExpanded(const QString &group, bool expanded)
{
    if (expanded == m_expanded.contains(group)) {
        return;
    }
    expanded ? void(m_expanded.insert(group)) : void(m_expanded.remove(group));
    const auto header = std::ranges::find_if(m_rows, [this, &group](const Row &row) {
        return row.entry < 0 && m_groups[row.group].backend->id() == group;
    });
    if (header == m_rows.end() || !m_text.isEmpty()) {
        return;
    }
    // Not a reset, so that the list stays where it is.
    const int first = int(header - m_rows.begin()) + 1;
    const qsizetype number = header->group;
    const QList<int> &entries = m_groups[number].entries;
    const int last = first + int(entries.size()) - 1;
    if (expanded) {
        beginInsertRows({}, first, last);
        for (int i = 0; i < entries.size(); ++i) {
            m_rows.insert(first + i, {number, entries[i]});
        }
        endInsertRows();
    } else {
        beginRemoveRows({}, first, last);
        m_rows.remove(first, entries.size());
        endRemoveRows();
    }
    Q_EMIT dataChanged(index(first - 1), index(first - 1), {ExpandedRole});
}
