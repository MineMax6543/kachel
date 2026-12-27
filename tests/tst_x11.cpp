// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on an X server of its own, see xserver.sh. The windows are ours, but are found and used like any others.
#include "kde/activewindow.h"
#include "kde/desktopactions.h"
#include "kde/idlewatch.h"
#include "kde/keysender.h"
#include "kde/plasma.h"
#include "kde/windowlist.h"

#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

class TestX11 : public QObject
{
    Q_OBJECT

    std::unique_ptr<QLineEdit> show(const QString &title)
    {
        auto edit = std::make_unique<QLineEdit>();
        edit->setWindowTitle(title);
        edit->resize(400, 60);
        edit->show();
        edit->activateWindow();
        return QTest::qWaitForWindowActive(edit.get()) ? std::move(edit) : nullptr;
    }

    static WindowList::Window find(const WindowList &list, const QString &title)
    {
        const auto window = std::ranges::find(list.windows(), title, &WindowList::Window::title);
        return window == list.windows().end() ? WindowList::Window() : *window;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(DesktopLink::isX11());
        QVERIFY(DesktopLink::instance());
        QTRY_VERIFY(!DesktopLink::instance()->workspaces().isEmpty()); // the window manager has started
    }

    void windows()
    {
        const auto first = show(u"First – ü"_s);
        const auto second = show(u"Second"_s);
        QVERIFY(first && second);
        // Like the deck on the screen, which is no window to switch to.
        QWindow tool;
        tool.setFlags(Qt::Tool | Qt::WindowStaysOnTopHint);
        tool.setTitle(u"Tool"_s);
        tool.resize(80, 80);
        tool.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tool));
        second->activateWindow();
        WindowList list;
        list.start();
        QTRY_VERIFY(find(list, u"Second"_s).active);
        QCOMPARE(list.windows().size(), 2);
        QVERIFY(list.isKnown());
        QCOMPARE(list.windows().first().title, u"First – ü"_s);
        QCOMPARE(list.windows().first().windowClass, QCoreApplication::applicationName());

        list.activate(find(list, u"First – ü"_s).id);
        QTRY_VERIFY(find(list, u"First – ü"_s).active);
        QVERIFY(first->isActiveWindow());
        list.toggleMinimized(find(list, u"First – ü"_s).id);
        QTRY_VERIFY(find(list, u"First – ü"_s).minimized);
        list.activate(find(list, u"First – ü"_s).id);
        QTRY_VERIFY(find(list, u"First – ü"_s).active && !find(list, u"First – ü"_s).minimized);
        list.stop();
        QVERIFY(list.windows().isEmpty());
    }

    void activeApp()
    {
        const auto window = show(u"Editor"_s);
        ActiveWindow active;
        QSignalSpy changed(&active, &ActiveWindow::changed);
        active.start();
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(changed[0][1].toString(), QCoreApplication::applicationName());
        window->setWindowTitle(u"Another title"_s);
        QTest::qWait(400);
        QCOMPARE(changed.size(), 1);
    }

    void workspaces()
    {
        const auto all = Plasma::virtualDesktops();
        QVERIFY(all.size() > 1); // openbox starts with four
        const auto window = show(u"Here"_s);
        WindowList list;
        list.start();
        QTRY_COMPARE(find(list, u"Here"_s).desktop, all.first().name);
        Plasma::nextDesktop();
        QTRY_VERIFY(!find(list, u"Here"_s).active);
        list.activate(find(list, u"Here"_s).id); // brings it here, or goes there
        QTRY_VERIFY(find(list, u"Here"_s).active);
        Plasma::switchDesktop(all.last().id);
        QTRY_VERIFY(!find(list, u"Here"_s).active);
        Plasma::nextDesktop(); // from the last to the first
        list.activate(find(list, u"Here"_s).id);
        QTRY_VERIFY(find(list, u"Here"_s).active);
        Plasma::switchDesktop(all.first().id);
    }

    void typing_data()
    {
        QTest::addColumn<QString>("text");
        QTest::newRow("usual") << u"Hello, World! 1+1=2 (#@~)"_s;
        QTest::newRow("not on the keyboard") << u"Grüße für 5 €: ñ → ж 日本"_s;
        // More different ones than there are free keys
        QString many;
        for (char16_t c = 0x400; c < 0x480; ++c) {
            many += QChar(c);
        }
        QTest::newRow("many") << many;
    }
    void typing()
    {
        QFETCH(const QString, text);
        const auto edit = show(u"Text"_s);
        KeySender sender({});
        QSignalSpy refused(&sender, &KeySender::refused);
        sender.type(text);
        QTRY_COMPARE_WITH_TIMEOUT(edit->text(), text, 15000);
        QCOMPARE(refused.size(), 0);
    }

    void hotkeys()
    {
        const auto edit = show(u"Text"_s);
        edit->setText(u"one two"_s);
        KeySender sender({});
        const auto press = [&sender](const QString &keys) {
            const QList<int> names = KeySender::keysyms(QKeySequence::fromString(keys));
            sender.press(names);
            sender.release(names);
        };
        press(u"Ctrl+Shift+Left"_s);
        QTRY_COMPARE(edit->selectedText(), u"two"_s);
        press(u"Ctrl+X"_s);
        QTRY_COMPARE(edit->text(), u"one "_s);
        press(u"Ctrl+V"_s);
        press(u"Shift+Home"_s);
        QTRY_COMPARE(edit->selectedText(), u"one two"_s);
        press(u"Shift+A"_s); // nothing stays pressed
        press(u"B"_s);
        QTRY_COMPARE(edit->text(), u"Ab"_s);
    }

    void away()
    {
        IdleWatch watch;
        QSignalSpy away(&watch, &IdleWatch::awayChanged);
        watch.start();
        QTRY_COMPARE_WITH_TIMEOUT(away.size(), 1, 14000);
        QCOMPARE(away[0][0].toBool(), true);
        KeySender sender({});
        sender.type(u"a"_s);
        QTRY_COMPARE(away.size(), 2);
        QCOMPARE(away[1][0].toBool(), false);
    }
};

QTEST_MAIN(TestX11)

#include "tst_x11.moc"
