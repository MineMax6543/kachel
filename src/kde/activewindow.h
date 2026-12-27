// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/kwinscript.h"

#include <QDBusContext>
#include <QObject>
#include <QTimer>

/**
 * Reports which app is in front.
 */
class ActiveWindow : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kachel.ActiveWindow")
public:
    explicit ActiveWindow(QObject *parent = nullptr);

    void start();

    /** Called by the script. Both are empty if no app is in front. */
    Q_SCRIPTABLE void activated(const QString &appId, const QString &windowClass);

Q_SIGNALS:
    /** Another app came to the front. Windows that belong to the desktop itself are left out. */
    void changed(const QString &appId, const QString &windowClass);

private:
    KWinScript m_script;
    QTimer m_settle;
    QString m_window; ///< the one that was in front last, where there is no KWin
    QString m_appId;
    QString m_windowClass;
};
