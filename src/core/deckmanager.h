// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/deckcontroller.h"

#include <QTimer>

#include <memory>
#include <vector>

class DeviceMonitor;

/** Finds decks, runs a controller for each, and brings them back after unplugging or sleep. */
class DeckManager : public QObject
{
    Q_OBJECT
public:
    /** Why a deck that is plugged in cannot be used. */
    enum class Problem { None, NoAccess, InUse, Failed };
    Q_ENUM(Problem)

    DeckManager(ProfileStore *store, ActionRegistry *registry, QObject *parent = nullptr);
    ~DeckManager() override;

    /** Starts looking for real decks. */
    void start();
    /** Adds a simulated deck, see FakeDevice::models(). */
    void addVirtualDeck(const QString &model = QStringLiteral("xl"));
    /** Runs @p device until it disconnects. @p node is its device file, if it has one. */
    void add(std::unique_ptr<DeckDevice> device, const QString &node = {});

    QList<DeckController *> decks() const;
    ProfileStore *store() const;
    Problem problem() const;
    /** The program that uses the deck, or a technical message, depending on problem(). */
    QString problemDetail() const;

    /** Whether nobody uses the computer. */
    void setAway(bool away);
    /** Whether the screen of the computer is locked. */
    void setLocked(bool locked);

    /** Describes the key with this context on any deck. */
    std::optional<ActionEvent> find(const QString &context) const;
    /** Whether the key with this context was deleted. Nobody knows while its deck is not connected. */
    bool isDeleted(const QString &context, const QString &device) const;
    /** The deck with this device ID, or nullptr. */
    DeckController *deck(const QString &id) const;

    /** Name of another program of this user that has @p node open, or an empty string. */
    static QString userOf(const QString &node);

Q_SIGNALS:
    /** Comes before any action on the deck is told that it is visible. */
    void deviceConnected(const DeckDevice *device);
    /** Comes after the last event of any action on the deck. */
    void deviceDisconnected(const QString &id);
    void wokeUp();
    void decksChanged();
    /** The controller is about to be deleted. */
    void deckRemoved(DeckController *deck);
    void problemChanged();

public Q_SLOTS:
    /** Tells that the computer is about to sleep, or that it is awake again. */
    void prepareForSleep(bool sleeping);

private:
    void scan();
    void remove(const DeckDevice *device);
    void setProblem(Problem problem, const QString &detail = {});

    struct Deck {
        QString node;
        std::unique_ptr<DeckController> controller;
    };

    ProfileStore *const m_store;
    ActionRegistry *const m_registry;
    std::vector<Deck> m_decks;
    DeviceMonitor *m_monitor = nullptr;
    QTimer m_retry;
    Problem m_problem = Problem::None;
    QString m_problemDetail;
    bool m_away = false;
    bool m_locked = false;
};
