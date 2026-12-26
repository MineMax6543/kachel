// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QSet>
#include <QtQmlIntegration>

class ActionBackend;
class ActionRegistry;

/**
 * All actions that can be placed on a key, or on a dial. Every category has a row of its own, followed by its
 * actions while it is open. A search text narrows the list down and opens what it finds.
 */
class ActionListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)
public:
    enum Role { GroupRole = Qt::UserRole, IsCategoryRole, ExpandedRole, UuidRole, NameRole, TooltipRole, ImageRole, DeckAppRole };

    explicit ActionListModel(ActionRegistry *registry, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString filterText() const;
    void setFilterText(const QString &text);

    /** Lists what fits a dial instead of a key. */
    void setForDials(bool dials);

    /** Opens or closes a category, and remembers it for the next start. */
    Q_INVOKABLE void toggle(const QString &group);
    void setExpanded(const QString &group, bool expanded);

Q_SIGNALS:
    void filterTextChanged();

private:
    struct Group {
        ActionBackend *backend;
        QList<int> entries; ///< of the registry, only those that match the search
    };
    struct Row {
        qsizetype group;
        int entry; ///< -1 for the category itself
    };

    void rebuild();
    bool isExpanded(const Group &group) const;

    ActionRegistry *const m_registry;
    QList<Group> m_groups;
    QList<Row> m_rows;
    QSet<QString> m_expanded; ///< IDs of backends
    QString m_text;
    bool m_forDials = false;
};
