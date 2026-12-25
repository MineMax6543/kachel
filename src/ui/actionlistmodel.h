// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QtQmlIntegration>

class ActionRegistry;

/** All actions that can be placed on a key. */
class ActionListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
public:
    enum Role { UuidRole = Qt::UserRole, NameRole, TooltipRole, CategoryRole, ImageRole };

    explicit ActionListModel(ActionRegistry *registry, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    ActionRegistry *const m_registry;
    QList<int> m_rows; ///< visible entries of the registry
};

/** The same, narrowed down by a search text. */
class ActionFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
public:
    explicit ActionFilterModel(ActionRegistry *registry, QObject *parent = nullptr);

    QString filterText() const;
    void setFilterText(const QString &text);

Q_SIGNALS:
    void filterTextChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    QString m_text;
};
