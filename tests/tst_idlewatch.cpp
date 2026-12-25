// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with a stand-in for the screen locker. With KACHEL_LIVE set and started
// in a real session, waits for the user to leave the mouse and keyboard alone and come back.
#include "kde/idlewatch.h"

#include <QDBusConnection>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeLocker : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")
public:
    bool active = false;

public Q_SLOTS:
    Q_SCRIPTABLE bool GetActive() const
    {
        return active;
    }

Q_SIGNALS:
    Q_SCRIPTABLE void ActiveChanged(bool active);
};

class TestIdleWatch : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void followsLocker()
    {
        if (qEnvironmentVariableIsSet("KACHEL_LIVE")) {
            QSKIP("not with a real locker");
        }
        FakeLocker locker;
        locker.active = true;
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(u"/ScreenSaver"_s, &locker, QDBusConnection::ExportScriptableContents));
        QVERIFY(bus.registerService(u"org.freedesktop.ScreenSaver"_s));
        IdleWatch watch;
        QSignalSpy locked(&watch, &IdleWatch::lockedChanged);
        watch.start();
        QTRY_COMPARE(locked.size(), 1); // was locked before
        QCOMPARE(locked.takeFirst().first().toBool(), true);
        Q_EMIT locker.ActiveChanged(false);
        QTRY_COMPARE(locked.size(), 1);
        QCOMPARE(locked.takeFirst().first().toBool(), false);
    }

    void followsUser()
    {
        if (!qEnvironmentVariableIsSet("KACHEL_LIVE")) {
            QSKIP("needs a real session");
        }
        IdleWatch watch;
        QSignalSpy away(&watch, &IdleWatch::awayChanged);
        watch.start();
        // Starts with nobody being away.
        const auto is = [&](bool expected) {
            return !away.isEmpty() && away.last().first().toBool() == expected;
        };
        QTRY_VERIFY_WITH_TIMEOUT(is(true), 30000);
        qInfo() << "away";
        if (QTest::qWaitFor([&] { return is(false); }, 15000)) {
            qInfo() << "back";
        }
    }
};

QTEST_MAIN(TestIdleWatch)
#include "tst_idlewatch.moc"
