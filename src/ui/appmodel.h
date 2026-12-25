// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/installedapps.h"

#include <QAbstractListModel>
#include <QtQmlIntegration>

/** Installed apps to choose from, filtered by what the user types. */
class AppModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
    /** IDs of running apps that are not in the start menu, such as games. Listed first. */
    Q_PROPERTY(QStringList extraApps READ extraApps WRITE setExtraApps NOTIFY extraAppsChanged)
public:
    enum Role { AppIdRole = Qt::UserRole + 1, NameRole, IconRole };

    explicit AppModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filterText() const;
    void setFilterText(const QString &text);
    QStringList extraApps() const;
    void setExtraApps(const QStringList &apps);

Q_SIGNALS:
    void filterTextChanged();
    void extraAppsChanged();

private:
    void filter();

    QList<InstalledApps::Info> m_all;
    QList<InstalledApps::Info> m_shown;
    QStringList m_extra;
    QString m_text;
};
