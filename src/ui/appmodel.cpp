// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/appmodel.h"

#include <algorithm>

AppModel::AppModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_all(InstalledApps::all())
    , m_shown(m_all)
{
}

int AppModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_shown.size());
}

QVariant AppModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const InstalledApps::Info &app = m_shown.at(index.row());
    switch (role) {
    case AppIdRole:
        return app.id;
    case Qt::DisplayRole:
    case NameRole:
        return app.name;
    case IconRole:
        return InstalledApps::icon(app);
    default:
        return {};
    }
}

QHash<int, QByteArray> AppModel::roleNames() const
{
    return {{AppIdRole, "itemId"}, {NameRole, "name"}, {IconRole, "iconName"}};
}

QString AppModel::filterText() const
{
    return m_text;
}

void AppModel::setFilterText(const QString &text)
{
    if (text != m_text) {
        m_text = text;
        filter();
        Q_EMIT filterTextChanged();
    }
}

QStringList AppModel::extraApps() const
{
    return m_extra;
}

void AppModel::setExtraApps(const QStringList &apps)
{
    if (apps != m_extra) {
        m_extra = apps;
        filter();
        Q_EMIT extraAppsChanged();
    }
}

void AppModel::filter()
{
    beginResetModel();
    m_shown.clear();
    const auto matches = [this](const InstalledApps::Info &app) {
        return app.name.contains(m_text, Qt::CaseInsensitive) || app.id.contains(m_text, Qt::CaseInsensitive);
    };
    for (const QString &id : std::as_const(m_extra)) {
        if (const InstalledApps::Info app = InstalledApps::find(id); matches(app)) {
            m_shown.append(app);
        }
    }
    std::ranges::copy_if(m_all, std::back_inserter(m_shown), matches);
    endResetModel();
}
