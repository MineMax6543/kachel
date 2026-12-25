// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with a stand-in for KWin. With KACHEL_LIVE set and started on the
// real session bus, asks the real KWin instead.
#include "kde/activewindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFile>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>
#include <QThread>

using namespace Qt::StringLiterals;

/** The scripting interface of KWin. Lives in its own thread, as KWin is another program. */
class FakeKWin : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Scripting")
public:
    QStringList log;
    QString script;

    void appear()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin"_s);
        bus.registerObject(u"/Scripting"_s, this, QDBusConnection::ExportScriptableSlots);
        bus.registerObject(u"/Scripting/Script3"_s, &run, QDBusConnection::ExportScriptableSlots);
        bus.registerService(u"org.kde.KWin"_s);
    }
    void vanish()
    {
        QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin"_s).unregisterService(u"org.kde.KWin"_s);
        QDBusConnection::disconnectFromBus(u"kwin"_s);
    }
    /** What the real script does when a window comes to the front. */
    void report(const QString &app, const QString &windowClass)
    {
        const auto target = QRegularExpression(uR"re(callDBus\("([^"]+)", "([^"]+)", "([^"]+)", "([^"]+)")re"_s).match(script);
        QDBusMessage call = QDBusMessage::createMethodCall(target.captured(1), target.captured(2), target.captured(3), target.captured(4));
        call.setArguments({app, windowClass});
        QDBusConnection(u"kwin"_s).send(call);
    }

public Q_SLOTS:
    Q_SCRIPTABLE int loadScript(const QString &path, const QString &name)
    {
        QFile file(path);
        script = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        log << "load "_L1 + name;
        return 3;
    }
    Q_SCRIPTABLE bool unloadScript(const QString &name)
    {
        log << "unload "_L1 + name;
        return true;
    }

private:
    QObject run;
};

class TestActiveWindow : public QObject
{
    Q_OBJECT

    QThread thread;
    FakeKWin *kwin = nullptr;

    void inKWin(const std::function<void()> &function)
    {
        QMetaObject::invokeMethod(kwin, function, Qt::BlockingQueuedConnection);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QGuiApplication::setDesktopFileName(u"org.kachel.kachel"_s);
        if (qEnvironmentVariableIsSet("KACHEL_LIVE")) {
            return;
        }
        // Never talk to the KWin that shows the desktop by accident.
        QVERIFY(!QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.kde.KWin"_s));
        kwin = new FakeKWin;
        kwin->moveToThread(&thread);
        thread.start();
    }

    void cleanupTestCase()
    {
        thread.quit();
        thread.wait();
        delete kwin;
    }

    void reportsWindows()
    {
        if (!kwin) {
            QSKIP("Only with the stand-in");
        }
        {
            ActiveWindow window;
            QSignalSpy changed(&window, &ActiveWindow::changed);
            window.start(); // KWin is not there yet
            inKWin([this] {
                kwin->appear();
            });
            QTRY_VERIFY(kwin->log.contains(u"load org.kachel.activewindow"_s));

            inKWin([this] {
                kwin->report(u"org.example.passing"_s, {}); // only for a moment
                kwin->report(u"org.example.app"_s, u"app"_s);
            });
            QTRY_COMPARE(changed.size(), 1);
            QCOMPARE(changed[0], (QVariantList{u"org.example.app"_s, u"app"_s}));

            // The own window and file dialogs leave everything as it is.
            inKWin([this] {
                kwin->report(u"org.kachel.kachel"_s, u"kachel"_s);
                kwin->report(u"org.freedesktop.impl.portal.desktop.kde"_s, {});
            });
            QTest::qWait(250);
            QCOMPARE(changed.size(), 1);

            // Only KWin may say which window is in front.
            QDBusConnection stranger = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"stranger"_s);
            QDBusMessage call = QDBusMessage::createMethodCall(QDBusConnection::sessionBus().baseService(), u"/ActiveWindow"_s, u"org.kachel.ActiveWindow"_s, u"activated"_s);
            call.setArguments({u"evil"_s, QString()});
            QDBusPendingCall pending = stranger.asyncCall(call);
            QTRY_VERIFY(pending.isFinished());
            QVERIFY(pending.isError());
            QTest::qWait(250);
            QCOMPARE(changed.size(), 1);

            // KWin restarts.
            inKWin([this] {
                kwin->vanish();
                kwin->log.clear();
                kwin->script.clear();
                kwin->appear();
            });
            QTRY_VERIFY(kwin->log.contains(u"load org.kachel.activewindow"_s));
            inKWin([this] {
                kwin->report({}, {});
            });
            QTRY_COMPARE(changed.size(), 2);
            kwin->log.clear();
        }
        QTRY_COMPARE(kwin->log, QStringList{u"unload org.kachel.activewindow"_s});
    }

    void live()
    {
        if (!qEnvironmentVariableIsSet("KACHEL_LIVE")) {
            QSKIP("KACHEL_LIVE is not set");
        }
        ActiveWindow window;
        QSignalSpy changed(&window, &ActiveWindow::changed);
        window.start();
        QVERIFY(changed.wait(3000));
        qInfo() << "In front:" << changed[0];
    }
};

QTEST_MAIN(TestActiveWindow)

#include "tst_activewindow.moc"
