// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QTimer>
#include <QtQmlIntegration>

#include <memory>

namespace KSysGuard
{
class SensorTreeModel;
}

/** Everything Plasma measures as a flat list, filtered by what the user types. */
class SensorModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
public:
    enum Role { ItemIdRole = Qt::UserRole + 1, NameRole, IconRole, GroupRole };

    explicit SensorModel(QObject *parent = nullptr);
    ~SensorModel() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filterText() const;
    void setFilterText(const QString &text);

Q_SIGNALS:
    void filterTextChanged();

private:
    struct Item {
        QString id;
        QString name;
        QString group;
    };

    void load();
    void collect(const QModelIndex &parent, const QString &group);
    void filter();

    std::unique_ptr<KSysGuard::SensorTreeModel> m_tree;
    QTimer m_load; ///< sensors arrive one by one
    QList<Item> m_all;
    QList<Item> m_shown;
    QString m_text;
};
