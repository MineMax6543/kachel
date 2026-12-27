// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QObject>
#include <QTimer>

#include <optional>

/** Reports which app is in front, whether somebody uses the computer, and whether it is locked or was asleep. */
class Presence : public QObject
{
    Q_OBJECT
public:
    explicit Presence(QObject *parent = nullptr);

    void start();

    /**
     * What InstalledApps calls the app in front. Empty if there is none, and nothing if it is one
     * that does not count, such as Kachel itself or the taskbar.
     */
    static std::optional<QString> appInFront();
    /** Since mouse or keyboard were used last. */
    static qint64 idleMilliseconds();
    static bool isLocked();

Q_SIGNALS:
    void appChanged(const QString &app);
    void awayChanged(bool away);
    void lockedChanged(bool locked);
    /** The computer was asleep. */
    void wokeUp();

private:
    void look();

    QTimer m_timer;
    QDateTime m_last; ///< when look() was called last
    QString m_candidate; ///< in front, but maybe only for a moment
    QString m_app;
    bool m_away = false;
    bool m_locked = false;
};
