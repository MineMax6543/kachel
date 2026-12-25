// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QProcess>
#include <QTest>

/** Plasma's service that measures the system, started on the bus of the test. It only reads. */
class Statistics
{
public:
    ~Statistics()
    {
        m_process.terminate();
        m_process.waitForFinished();
    }
    bool start()
    {
        m_process.setProcessChannelMode(QProcess::ForwardedChannels);
        m_process.start(QStringLiteral("ksystemstats"), QStringList());
        return m_process.waitForStarted() && QTest::qWaitFor([] {
            return QDBusConnection::sessionBus().interface()->isServiceRegistered(QStringLiteral("org.kde.ksystemstats1")).value();
        });
    }

private:
    QProcess m_process;
};
