// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with a stand-in for KWin.
#include "core/imageloader.h"
#include "kde/desktopactions.h"
#include "kde/windowsapp.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QTest>

using namespace Qt::StringLiterals;

class FakeRunner : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.krunner1")
public:
    QStringList log;

public Q_SLOTS:
    Q_SCRIPTABLE void Run(const QString &id, const QString &action)
    {
        log << id + action;
    }
};

class TestWindowsApp : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        // Never talk to the KWin that shows the desktop by accident.
        QVERIFY(!QDBusConnection::sessionBus().interface()->isServiceRegistered(u"org.kde.KWin"_s));
    }

    void windows()
    {
        FakeRunner runner;
        QDBusConnection kwin = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin"_s);
        kwin.registerObject(u"/WindowsRunner"_s, &runner, QDBusConnection::ExportScriptableSlots);

        WindowList list;
        WindowsApp app(&list);
        QList<ViewKey> keys;
        connect(&app, &DeckApp::changed, this, [&keys](const QList<ViewKey> &shown) {
            keys = shown;
        });
        app.start();
        QCOMPARE(keys.size(), 1); // says that it is loading
        list.report(u"[]"_s);
        QCOMPARE(keys.size(), 1);
        QCOMPARE(keys.first().name, u"No windows"_s);
        app.press(keys.first().id);

        list.report(uR"([{"id": "{a}", "title": "Notes <1> — Editor", "app": "", "windowClass": "Editor", "active": true},
            {"id": "{b}", "title": "", "app": "org.example.gone", "windowClass": "gone", "minimized": true, "desktop": "Games"},
            {"id": "{ghost}", "title": "", "app": "", "windowClass": ""}])"_s);
        QCOMPARE(keys.size(), 2);
        QCOMPARE(keys[0].name, u"Notes <1>"_s); // the icon tells the app
        QCOMPARE(keys[1].name, u"org.example.gone, minimized"_s);
        QVERIFY(keys[1].image.contains(u"Games"_s));
        for (const ViewKey &key : std::as_const(keys)) {
            QVERIFY(!ImageLoader::load(key.image, 96).isNull());
        }
        QVERIFY(kwin.registerService(u"org.kde.KWin"_s));
        app.press(u"{a}"_s); // is in front, so it goes away
        app.press(u"{b}"_s);
        app.press(u"{c}"_s); // was closed just now
        QTRY_COMPARE(runner.log, QStringList({u"2_{a}"_s, u"0_{b}"_s}));
    }

    void onlyKWinReports()
    {
        DesktopActions actions({});
        QList<ViewKey> keys;
        connect(&actions, &ActionBackend::viewRequested, this, [&keys](const QString &, const QList<ViewKey> &shown) {
            keys = shown;
        });
        ActionEvent press;
        press.context = u"key"_s;
        press.action = DesktopActions::Windows;
        actions.keyDown(press);
        QCOMPARE(keys.size(), 1);
        QDBusConnection stranger = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"stranger"_s);
        const auto report = [&stranger] {
            QDBusMessage call = QDBusMessage::createMethodCall(QDBusConnection::sessionBus().baseService(), u"/WindowList"_s, u"org.kachel.WindowList"_s, u"report"_s);
            call.setArguments({uR"([{"id": "{evil}", "title": "Evil"}])"_s});
            QDBusPendingCall pending = stranger.asyncCall(call);
            return QTest::qWaitFor([&pending] { return pending.isFinished(); }) ? pending.error().name() : QString();
        };
        QCOMPARE(report(), u"org.freedesktop.DBus.Error.AccessDenied"_s);
        QCOMPARE(keys.first().id, u"none"_s);
        actions.viewClosed(u"key"_s);
        QCOMPARE(report(), u"org.freedesktop.DBus.Error.UnknownObject"_s); // nobody listens any more
    }
};

QTEST_MAIN(TestWindowsApp)

#include "tst_windowsapp.moc"
