// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/sensormodel.h"

#include <KLocalizedString>

#include <sensors/SensorTreeModel.h>

#include <algorithm>

using namespace Qt::StringLiterals;

SensorModel::SensorModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_tree(std::make_unique<KSysGuard::SensorTreeModel>())
{
    m_load.setSingleShot(true);
    m_load.setInterval(0);
    connect(&m_load, &QTimer::timeout, this, &SensorModel::load);
    connect(m_tree.get(), &QAbstractItemModel::rowsInserted, &m_load, qOverload<>(&QTimer::start));
    connect(m_tree.get(), &QAbstractItemModel::rowsRemoved, &m_load, qOverload<>(&QTimer::start));
    connect(m_tree.get(), &QAbstractItemModel::modelReset, &m_load, qOverload<>(&QTimer::start));
    load();
}

SensorModel::~SensorModel() = default;

int SensorModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shown.size());
}

QVariant SensorModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Item &item = m_shown.at(index.row());
    switch (role) {
    case ItemIdRole:
        return item.id;
    case Qt::DisplayRole:
    case NameRole:
        return item.name;
    case IconRole:
        return QString();
    case GroupRole:
        return item.group;
    default:
        return {};
    }
}

QHash<int, QByteArray> SensorModel::roleNames() const
{
    return {{ItemIdRole, "itemId"}, {NameRole, "name"}, {IconRole, "iconName"}, {GroupRole, "group"}};
}

QString SensorModel::filterText() const
{
    return m_text;
}

void SensorModel::setFilterText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        filter();
        Q_EMIT filterTextChanged();
    }
}

void SensorModel::load()
{
    m_all.clear();
    collect({}, {});

    // What most people look for comes first, with names that say it all.
    const QList<std::pair<QLatin1StringView, QString>> common{
        {"cpu/all/usage"_L1, i18n("CPU usage")},
        {"cpu/all/averageTemperature"_L1, i18n("CPU temperature")},
        {"memory/physical/usedPercent"_L1, i18n("Memory usage")},
        {"gpu/all/usage"_L1, i18n("Graphics card usage")},
        {"gpu/gpu0/temperature"_L1, i18n("Graphics card temperature")},
        {"network/all/download"_L1, i18n("Download speed")},
        {"network/all/upload"_L1, i18n("Upload speed")},
        {"disk/all/usedPercent"_L1, i18n("Disk space used")},
    };
    QList<Item> first;
    for (const auto &[id, name] : common) {
        if (std::ranges::find(m_all, id, &Item::id) != m_all.end()) {
            first.append({id, name, i18nc("group of sensors", "Common")});
        }
    }
    m_all = first + m_all;
    filter();
}

void SensorModel::collect(const QModelIndex &parent, const QString &group)
{
    for (int row = 0; row < m_tree->rowCount(parent); ++row) {
        const QModelIndex index = m_tree->index(row, 0, parent);
        const QString name = index.data().toString();
        const QString id = index.data(KSysGuard::SensorTreeModel::SensorId).toString();
        if (m_tree->rowCount(index) > 0) {
            collect(index, group.isEmpty() ? name : i18nc("group and group inside it", "%1 › %2", group, name));
        } else if (!group.isEmpty() && !id.isEmpty() && !id.contains(u'\\') && !id.contains(u'(')) { // not empty groups and patterns for several sensors
            m_all.append({id, name, group});
        }
    }
}

void SensorModel::filter()
{
    const QStringList words = m_text.split(u' ', Qt::SkipEmptyParts);
    beginResetModel();
    m_shown.clear();
    std::ranges::copy_if(m_all, std::back_inserter(m_shown), [&words](const Item &item) {
        return std::ranges::all_of(words, [&item](const QString &word) {
            return item.name.contains(word, Qt::CaseInsensitive) || item.group.contains(word, Qt::CaseInsensitive) || item.id.contains(word, Qt::CaseInsensitive);
        });
    });
    endResetModel();
}
