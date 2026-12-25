// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <memory>

class IdleNotifier;

/** Reports whether somebody uses the computer and whether its screen is locked. */
class IdleWatch : public QObject
{
    Q_OBJECT
public:
    explicit IdleWatch(QObject *parent = nullptr);
    ~IdleWatch() override;

    void start();

Q_SIGNALS:
    /**
     * Nobody has touched mouse and keyboard for some seconds, or somebody has again. Watching a
     * video does not count as use, and neither do the keys of the deck.
     */
    void awayChanged(bool away);
    void lockedChanged(bool locked);

private:
    void watchLocker();

    std::unique_ptr<IdleNotifier> m_notifier;
};
