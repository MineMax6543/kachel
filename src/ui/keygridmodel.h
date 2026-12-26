// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QtQmlIntegration>

class ActionRegistry;
class DeckController;

/** The keys or the dials of the page that is shown on the deck, one row for each. */
class KeyGridModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(int columns READ columns NOTIFY layoutSizeChanged)
    Q_PROPERTY(int rows READ rows NOTIFY layoutSizeChanged)
public:
    enum Role { ImageRole = Qt::UserRole, OccupiedRole, NameRole, FolderRole, StepsRole, ViewRole };

    enum class Part { Keys, Dials };

    KeyGridModel(ActionRegistry *registry, Part part, QObject *parent = nullptr);

    void setDeck(DeckController *deck);
    int columns() const;
    int rows() const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void layoutSizeChanged();

private:
    /** What the deck calls the thing in this row, see DeckSlot. */
    int slot(int row) const;
    void update(int slot, const QList<int> &roles = {});

    ActionRegistry *const m_registry;
    const Part m_part;
    QPointer<DeckController> m_deck;
};
