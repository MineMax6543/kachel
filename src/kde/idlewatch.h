// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QObject>
#include <QSet>

#include <memory>

class IdleNotifier;
class IdleTimer;

/** Reports whether somebody uses the computer and whether its screen is locked. */
class IdleWatch : public QObject, protected QDBusContext
{
    Q_OBJECT
public:
    explicit IdleWatch(QObject *parent = nullptr);
    ~IdleWatch() override;

    void start();

private Q_SLOTS:
    /** GNOME calls this after somebody was away for long enough, and when they are back. */
    void watchFired(uint id);
    void lockChanged(bool locked);

Q_SIGNALS:
    /**
     * Nobody has touched mouse and keyboard for some seconds, or somebody has again. Watching a
     * video does not count as use, and neither do the keys of the deck.
     */
    void awayChanged(bool away);
    void lockedChanged(bool locked);

private:
    void watchLocker();
    void watchGnome();
    void askGnome(bool away);
    void setLocked(const QString &locker, bool locked);

    std::unique_ptr<IdleNotifier> m_notifier;
    std::unique_ptr<IdleTimer> m_timer;
    uint m_awayWatch = 0;
    uint m_backWatch = 0;
    QSet<QString> m_lockers; ///< paths of those that say that the screen is locked
};
