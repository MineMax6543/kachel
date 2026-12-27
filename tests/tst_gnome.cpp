// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with stand-ins for the extension in GNOME Shell and for Mutter.
#include "kde/activewindow.h"
#include "kde/desktopactions.h"
#include "kde/idlewatch.h"
#include "kde/plasma.h"
#include "kde/windowlist.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

const QString Bus = u"gnome"_s;

class FakeShell : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kachel.Shell")
public:
    QString answer;
    QStringList log;

public Q_SLOTS:
    Q_SCRIPTABLE QString Describe()
    {
        return answer;
    }
    Q_SCRIPTABLE void Activate(const QString &id)
    {
        log << "activate "_L1 + id;
    }
    Q_SCRIPTABLE void Minimize(const QString &id)
    {
        log << "minimize "_L1 + id;
    }
    Q_SCRIPTABLE void SwitchWorkspace(int number)
    {
        log << u"go to %1"_s.arg(number);
    }
    Q_SCRIPTABLE void StepWorkspace(int by)
    {
        log << u"step %1"_s.arg(by);
    }

Q_SIGNALS:
    Q_SCRIPTABLE void Changed();
};

class FakeIdleMonitor : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.gnome.Mutter.IdleMonitor")
public:
    qulonglong after = 0;
    int activeWatches = 0;

public Q_SLOTS:
    Q_SCRIPTABLE uint AddIdleWatch(qulonglong interval)
    {
        after = interval;
        return 1;
    }
    Q_SCRIPTABLE uint AddUserActiveWatch()
    {
        return uint(++activeWatches + 1);
    }

Q_SIGNALS:
    Q_SCRIPTABLE void WatchFired(uint id);
};

class FakeLocker : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.gnome.ScreenSaver")
public Q_SLOTS:
    Q_SCRIPTABLE bool GetActive()
    {
        return false;
    }
Q_SIGNALS:
    Q_SCRIPTABLE void ActiveChanged(bool active);
};

class TestGnome : public QObject
{
    Q_OBJECT

    FakeShell shell;
    FakeIdleMonitor monitor;
    FakeLocker locker;

private Q_SLOTS:
    void initTestCase()
    {
        QGuiApplication::setDesktopFileName(u"org.kachel.kachel"_s);
        // Never talk to the GNOME that shows the desktop by accident.
        QVERIFY(!QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.gnome.Shell"_s));
        QVERIFY(DesktopLink::isGnome());
    }

    void withoutExtension()
    {
        WindowList list;
        list.start();
        QTest::qWait(100);
        QVERIFY(!list.isKnown());
        QVERIFY(list.windows().isEmpty());
        QVERIFY(Plasma::virtualDesktops().isEmpty());
    }

    void onlyWhatGnomeHas()
    {
        QStringList names;
        const auto actions = DesktopActions({}).actions();
        for (const ActionDefinition &action : actions) {
            if (action.visible) {
                names.append(action.uuid);
            }
        }
        QVERIFY(names.contains(DesktopActions::Windows) && names.contains(DesktopActions::VirtualDesktop));
        QVERIFY(!names.contains(DesktopActions::KdeShortcut) && !names.contains(DesktopActions::Activity));
        QCOMPARE(actions.size(), names.size() + 2); // keys that have them already stay
    }

    void windows()
    {
        shell.answer = uR"({"workspaces": ["Workspace 1", "Workspace 2"], "windows": [
            {"id": "7", "title": "Notes", "app": "org.gnome.TextEditor.desktop", "windowClass": "org.gnome.TextEditor", "workspace": 0, "active": true, "minimized": false},
            {"id": "9", "title": "Web", "app": "", "windowClass": "firefox", "workspace": 1, "active": false, "minimized": true}]})"_s;
        ActiveWindow active;
        QSignalSpy front(&active, &ActiveWindow::changed);
        active.start();
        WindowList list;
        list.start();

        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, Bus);
        bus.registerObject(u"/org/kachel/Shell"_s, &shell, QDBusConnection::ExportScriptableContents);
        QVERIFY(bus.registerService(u"org.gnome.Shell"_s));
        QTRY_VERIFY(list.isKnown());
        QCOMPARE(list.windows().size(), 2);
        QCOMPARE(list.windows()[0].app, u"org.gnome.TextEditor"_s);
        QVERIFY(list.windows()[0].active);
        QCOMPARE(list.windows()[1].desktop, u"Workspace 2"_s);
        QVERIFY(list.windows()[1].minimized);
        QTRY_COMPARE(front.size(), 1);
        QCOMPARE(front[0], (QVariantList{u"org.gnome.TextEditor"_s, u"org.gnome.TextEditor"_s}));

        QCOMPARE(Plasma::virtualDesktops().size(), 2);
        list.activate(u"9"_s);
        list.toggleMinimized(u"7"_s);
        Plasma::switchDesktop(u"1"_s);
        Plasma::previousDesktop();
        QTRY_COMPARE(shell.log, (QStringList{u"activate 9"_s, u"minimize 7"_s, u"go to 1"_s, u"step -1"_s}));

        shell.answer.replace("true"_L1, "false"_L1);
        Q_EMIT shell.Changed();
        QTRY_COMPARE(front.size(), 2); // none in front
        bus.unregisterObject(u"/org/kachel/Shell"_s); // turned off
        Q_EMIT shell.Changed();
        bus.unregisterService(u"org.gnome.Shell"_s);
        QTRY_VERIFY(!list.isKnown());
        QTest::qWait(250);
        QCOMPARE(front.size(), 2);
    }

    void awayAndLocked()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, Bus);
        bus.registerObject(u"/org/gnome/Mutter/IdleMonitor/Core"_s, &monitor, QDBusConnection::ExportScriptableContents);
        bus.registerObject(u"/org/gnome/ScreenSaver"_s, &locker, QDBusConnection::ExportScriptableContents);
        bus.registerService(u"org.gnome.Mutter.IdleMonitor"_s);
        bus.registerService(u"org.gnome.ScreenSaver"_s);
        IdleWatch watch;
        QSignalSpy away(&watch, &IdleWatch::awayChanged);
        QSignalSpy locked(&watch, &IdleWatch::lockedChanged);
        watch.start();
        QTRY_COMPARE(monitor.after, 10000U);
        for (int i = 1; i <= 2; ++i) {
            QTest::qWait(50);
            Q_EMIT monitor.WatchFired(1);
            QTRY_COMPARE(monitor.activeWatches, i);
            QTRY_COMPARE(away.size(), 2 * i - 1);
            QCOMPARE(away.last()[0].toBool(), true);
            QTest::qWait(50);
            Q_EMIT monitor.WatchFired(uint(i + 1));
            QTRY_COMPARE(away.size(), 2 * i);
            QCOMPARE(away.last()[0].toBool(), false);
        }
        Q_EMIT locker.ActiveChanged(true);
        QTRY_COMPARE(locked.size(), 1);
        Q_EMIT locker.ActiveChanged(false);
        QTRY_COMPARE(locked.size(), 2);
        QCOMPARE(locked[1][0].toBool(), false);
    }
};

QTEST_MAIN(TestGnome)

#include "tst_gnome.moc"
