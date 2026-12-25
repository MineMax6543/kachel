// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QObject>
#include <QTimer>

/**
 * Reports which app is in front. Wayland does not tell apps about each other's windows, so a
 * small script inside KWin does. It is loaded again when KWin restarts.
 */
class ActiveWindow : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kachel.ActiveWindow")
public:
    explicit ActiveWindow(QObject *parent = nullptr);
    ~ActiveWindow() override;

    void start();

    /** Called by the script. Both are empty if no app is in front. */
    Q_SCRIPTABLE void activated(const QString &appId, const QString &windowClass);

Q_SIGNALS:
    /** Another app came to the front. Windows that belong to the desktop itself are left out. */
    void changed(const QString &appId, const QString &windowClass);

private:
    void load();

    QTimer m_settle;
    QTimer m_retry;
    int m_attempts = 0;
    QString m_appId;
    QString m_windowClass;
};
