// SPDX-License-Identifier: GPL-3.0-or-later
// What Windows and macOS do for Kachel. Runs on their real desktop, so only on test machines.
#include "kde/installedapps.h"
#include "kde/keysender.h"
#include "portable/presence.h"
#include "portable/systemmixer.h"

#include <QFileInfo>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

class TestNative : public QObject
{
    Q_OBJECT

    static QList<int> keys(const QString &text)
    {
        return KeySender::keysyms(QKeySequence::fromString(text, QKeySequence::PortableText));
    }

private Q_SLOTS:
    void keyNumbers_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QList<int>>("expected");
#ifdef Q_OS_WIN
        QTest::newRow("control") << u"Ctrl+C"_s << QList<int>{0xa2, 'C'};
        QTest::newRow("modifiers") << u"Meta+Ctrl+Alt+Shift+F13"_s << QList<int>{0xa2, 0xa4, 0xa0, 0x15b, 0x7c};
        QTest::newRow("arrow") << u"Left"_s << QList<int>{0x125};
        QTest::newRow("modifier only") << u"Meta"_s << QList<int>{0x15b};
#else
        QTest::newRow("command") << u"Ctrl+C"_s << QList<int>{0x37, 8};
        QTest::newRow("modifiers") << u"Meta+Ctrl+Alt+Shift+F13"_s << QList<int>{0x3b, 0x3a, 0x38, 0x37, 0x69};
        QTest::newRow("arrow") << u"Left"_s << QList<int>{0x7b};
        QTest::newRow("key number zero") << u"A"_s << QList<int>{0};
#endif
        QTest::newRow("unknown") << u"Launch Mail"_s << QList<int>{};
        QTest::newRow("nothing") << QString() << QList<int>{};
    }
    void keyNumbers()
    {
        QFETCH(QString, text);
        QTEST(keys(text), "expected");
    }

    /** Into a window of its own, and back out of the system. */
    void typing()
    {
        QLineEdit edit;
        edit.show();
        edit.activateWindow();
        if (!QTest::qWaitForWindowActive(&edit)) {
            QSKIP("The window does not get the keyboard here");
        }
        edit.setFocus();
        KeySender sender({});
        QSignalSpy refused(&sender, &KeySender::refused);
        sender.type(u"Grüße, 5 €"_s);
        if (!refused.isEmpty()) {
            QSKIP("Pressing keys is not allowed here");
        }
        QTRY_COMPARE(edit.text(), u"Grüße, 5 €"_s);
        sender.type(u"🙂"_s); // for itself, as Qt on Windows takes these in before what is waiting
        QTRY_COMPARE(edit.text(), u"Grüße, 5 €🙂"_s);
        for (const QString &shortcut : {u"Ctrl+A"_s, u"Shift+X"_s, u"Left"_s, u"Y"_s}) {
            const QList<int> combination = keys(shortcut);
            sender.press(combination);
            sender.release(combination);
        }
        QTRY_COMPARE(edit.text(), u"yX"_s);
    }

    void presence()
    {
        QVERIFY(Presence::idleMilliseconds() >= 0);
        QVERIFY(!Presence::isLocked());
        qInfo() << "In front:" << Presence::appInFront() << "idle:" << Presence::idleMilliseconds();
        QLineEdit own;
        own.show();
        own.activateWindow();
        if (QTest::qWaitForWindowActive(&own)) {
            QVERIFY(!Presence::appInFront()); // Kachel itself does not count
        }
    }

    void volume()
    {
        SystemMixer mixer;
        mixer.start();
        qInfo() << "Apps with sound:" << mixer.apps();
        QVERIFY(!mixer.level(u"no such app"_s));
        for (const QString &target : {QString(AudioMixer::Output), QString(AudioMixer::Input)}) {
            const auto before = mixer.level(target);
            if (!before) {
                qInfo() << "No device for" << target;
                continue;
            }
            const int wanted = before->percent > 50 ? 25 : 75;
            mixer.setVolume(target, wanted);
            QTRY_VERIFY(mixer.level(target) && std::abs(mixer.level(target)->percent - wanted) <= 5); // some know only steps
            mixer.setMuted(target, !before->muted);
            mixer.setMuted(target, before->muted);
            QTRY_VERIFY(mixer.level(target)->muted == before->muted);
            mixer.setVolume(target, before->percent);
        }
    }

    void apps()
    {
        const QList<InstalledApps::Info> all = InstalledApps::all();
        QVERIFY(!all.isEmpty());
        qInfo() << all.size() << "apps, such as";
        for (const InstalledApps::Info &app : all.first(std::min<qsizetype>(all.size(), 5))) {
            qInfo().noquote() << app.id << "=" << app.name;
        }
        const auto withPicture = std::ranges::count_if(all.first(std::min<qsizetype>(all.size(), 10)), [](const InstalledApps::Info &app) {
            return QFileInfo(InstalledApps::icon(app)).isFile();
        });
        QVERIFY(withPicture > 0);
        QCOMPARE(InstalledApps::find(all[0].id).name, all[0].name);
        QVERIFY(!InstalledApps::start({}));
    }
};

QTEST_MAIN(TestNative)

#include "tst_native.moc"
