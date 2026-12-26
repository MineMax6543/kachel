// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with stand-ins for the parts of Plasma that the actions talk to.
#include "kde/desktopactions.h"
#include "kde/plasma.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <xkbcommon/xkbcommon-keysyms.h>

using namespace Qt::StringLiterals;

const QString Bus = u"plasma"_s;

struct DesktopEntry {
    uint position = 0;
    QString id;
    QString name;
};
Q_DECLARE_METATYPE(DesktopEntry)
QDBusArgument &operator<<(QDBusArgument &argument, const DesktopEntry &entry)
{
    argument.beginStructure();
    argument << entry.position << entry.id << entry.name;
    argument.endStructure();
    return argument;
}
const QDBusArgument &operator>>(const QDBusArgument &argument, DesktopEntry &entry)
{
    argument.beginStructure();
    argument >> entry.position >> entry.id >> entry.name;
    argument.endStructure();
    return argument;
}

class FakePortal : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.RemoteDesktop")
public:
    bool agrees = true;
    int delay = 0;
    int sessions = 0;
    QString givenToken;
    QStringList keys;

public Q_SLOTS:
    Q_SCRIPTABLE QDBusObjectPath CreateSession(const QVariantMap &options)
    {
        ++sessions;
        const QString session = "/org/freedesktop/portal/desktop/session/x/"_L1 + options[u"session_handle_token"_s].toString();
        return answer(options, {{u"session_handle"_s, session}});
    }
    Q_SCRIPTABLE QDBusObjectPath SelectDevices(const QDBusObjectPath &, const QVariantMap &options)
    {
        if (options[u"types"_s].toUInt() != 1 || options[u"persist_mode"_s].toUInt() != 2) {
            sendErrorReply(QDBusError::InvalidArgs);
        }
        givenToken = options[u"restore_token"_s].toString();
        return answer(options, {});
    }
    Q_SCRIPTABLE QDBusObjectPath Start(const QDBusObjectPath &, const QString &, const QVariantMap &options)
    {
        return answer(options, {{u"devices"_s, 1U}, {u"restore_token"_s, u"token%1"_s.arg(sessions)}}, delay, agrees);
    }
    Q_SCRIPTABLE void NotifyKeyboardKeysym(const QDBusObjectPath &, const QVariantMap &, int key, uint pressed)
    {
        keys << (pressed ? u"+"_s : u"-"_s) + QString::number(key, 16);
    }

private:
    QDBusObjectPath answer(const QVariantMap &options, const QVariantMap &results, int wait = 0, bool ok = true)
    {
        const QString path = u"/org/freedesktop/portal/desktop/request/%1/%2"_s.arg(message().service().sliced(1).replace(u'.', u'_'), options[u"handle_token"_s].toString());
        QTimer::singleShot(wait, this, [path, results, ok] {
            QDBusMessage response = QDBusMessage::createSignal(path, u"org.freedesktop.portal.Request"_s, u"Response"_s);
            response.setArguments({ok ? 0U : 1U, results});
            QDBusConnection(Bus).send(response);
        });
        return QDBusObjectPath(path);
    }
};

class FakeShortcuts : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KGlobalAccel")
public Q_SLOTS:
    Q_SCRIPTABLE QList<QStringList> allMainComponents()
    {
        return {{u"kwin"_s, u"KWin"_s, {}, {}}, {u"kmix"_s, u"Audio Volume"_s, {}, {}}};
    }
    Q_SCRIPTABLE QList<QStringList> allActionsForComponent(const QStringList &component)
    {
        if (component.value(0) != "kwin"_L1) {
            return {};
        }
        return {{u"kwin"_s, u"Overview"_s, u"KWin"_s, u"Toggle Overview"_s}, {u"kwin"_s, u"Expose"_s, u"KWin"_s, u"Show Windows"_s}};
    }
    Q_SCRIPTABLE QDBusObjectPath getComponent(const QString &component)
    {
        return QDBusObjectPath("/component/"_L1 + component);
    }
};

class FakeComponent : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kglobalaccel.Component")
public:
    QStringList invoked;

public Q_SLOTS:
    Q_SCRIPTABLE void invokeShortcut(const QString &name)
    {
        invoked << name;
    }
};

class FakeDesktops : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin.VirtualDesktopManager")
    Q_PROPERTY(QString current MEMBER current)
    Q_PROPERTY(QList<DesktopEntry> desktops READ desktops)
public:
    QString current;
    static QList<DesktopEntry> desktops()
    {
        return {{0, u"id-work"_s, u"Work"_s}, {1, u"id-games"_s, u"Games"_s}};
    }
};

class FakeKWin : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")
public:
    QStringList log;

public Q_SLOTS:
    Q_SCRIPTABLE void nextDesktop()
    {
        log << u"next"_s;
    }
    Q_SCRIPTABLE void previousDesktop()
    {
        log << u"previous"_s;
    }
};

class FakeActivities : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.ActivityManager.Activities")
public:
    QStringList log;

public Q_SLOTS:
    Q_SCRIPTABLE QStringList ListActivities()
    {
        return {u"a2"_s, u"a1"_s};
    }
    Q_SCRIPTABLE QString ActivityName(const QString &id)
    {
        return id == "a1"_L1 ? u"Default"_s : u"Travel"_s;
    }
    Q_SCRIPTABLE bool SetCurrentActivity(const QString &id)
    {
        log << id;
        return true;
    }
    Q_SCRIPTABLE bool NextActivity()
    {
        log << u"next"_s;
        return true;
    }
};

/** Lives in its own thread, as Plasma is made of other programs. */
struct FakePlasma : public QObject {
    FakePortal portal;
    FakeShortcuts shortcuts;
    FakeComponent component;
    FakeDesktops desktops;
    FakeKWin kwin;
    FakeActivities activities;

    FakePlasma()
    {
        for (QObject *part : std::initializer_list<QObject *>{&portal, &shortcuts, &component, &desktops, &kwin, &activities}) {
            part->setParent(this);
        }
    }
    ~FakePlasma() override
    {
        for (QObject *part : std::initializer_list<QObject *>{&portal, &shortcuts, &component, &desktops, &kwin, &activities}) {
            part->setParent(nullptr);
        }
    }

    void appear()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, Bus);
        constexpr auto slots_ = QDBusConnection::ExportScriptableSlots;
        bool ok = bus.registerObject(u"/org/freedesktop/portal/desktop"_s, &portal, slots_);
        ok &= bus.registerObject(u"/kglobalaccel"_s, &shortcuts, slots_);
        ok &= bus.registerObject(u"/component/kwin"_s, &component, slots_);
        ok &= bus.registerObject(u"/VirtualDesktopManager"_s, &desktops, QDBusConnection::ExportAllProperties);
        ok &= bus.registerObject(u"/KWin"_s, &kwin, slots_);
        ok &= bus.registerObject(u"/ActivityManager/Activities"_s, &activities, slots_);
        for (const auto &name : {u"org.freedesktop.portal.Desktop"_s, u"org.kde.kglobalaccel"_s, u"org.kde.KWin"_s, u"org.kde.ActivityManager"_s}) {
            ok &= bus.registerService(name);
        }
        if (!ok) {
            qFatal("The stand-ins could not be set up");
        }
    }
};

class TestDesktopActions : public QObject
{
    Q_OBJECT

    QThread thread;
    FakePlasma *plasma = nullptr;
    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<DesktopActions> actions;

    void inPlasma(const std::function<void()> &function)
    {
        QMetaObject::invokeMethod(plasma, function, Qt::BlockingQueuedConnection);
    }
    template<typename T>
    T ask(const std::function<T()> &function)
    {
        T result;
        inPlasma([&] {
            result = function();
        });
        return result;
    }
    QStringList keys()
    {
        return ask<QStringList>([this] {
            return plasma->portal.keys;
        });
    }
    static ActionEvent event(QLatin1StringView action, const QJsonObject &settings)
    {
        ActionEvent event;
        event.context = u"context"_s;
        event.action = action;
        event.settings = settings;
        return event;
    }
    void press(QLatin1StringView action, const QJsonObject &settings)
    {
        actions->keyDown(event(action, settings));
        actions->keyUp(event(action, settings));
    }
    static QString hex(int key)
    {
        return QString::number(key, 16);
    }

private Q_SLOTS:
    void initTestCase()
    {
        qDBusRegisterMetaType<DesktopEntry>();
        qDBusRegisterMetaType<QList<DesktopEntry>>();
        qDBusRegisterMetaType<QList<QStringList>>();
        plasma = new FakePlasma;
        plasma->moveToThread(&thread);
        thread.start();
        inPlasma([this] {
            plasma->appear();
        });
    }

    void cleanupTestCase()
    {
        plasma->deleteLater();
        thread.quit();
        thread.wait();
        QDBusConnection::disconnectFromBus(Bus);
    }

    void init()
    {
        inPlasma([this] {
            plasma->portal.agrees = true;
            plasma->portal.delay = 0;
            plasma->portal.sessions = 0;
            plasma->portal.keys.clear();
        });
        dir = std::make_unique<QTemporaryDir>();
        actions = std::make_unique<DesktopActions>(dir->filePath(u"state/token"_s));
    }

    void keysyms_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QList<int>>("keys");
        QTest::newRow("letter") << u"C"_s << QList<int>{XKB_KEY_c};
        QTest::newRow("control") << u"Ctrl+C"_s << QList<int>{XKB_KEY_Control_L, XKB_KEY_c};
        QTest::newRow("all modifiers") << u"Meta+Ctrl+Alt+Shift+F5"_s << QList<int>{XKB_KEY_Control_L, XKB_KEY_Alt_L, XKB_KEY_Shift_L, XKB_KEY_Super_L, XKB_KEY_F5};
        QTest::newRow("symbol") << u"Ctrl++"_s << QList<int>{XKB_KEY_Control_L, XKB_KEY_plus};
        QTest::newRow("umlaut") << u"Ctrl+Ä"_s << QList<int>{XKB_KEY_Control_L, XKB_KEY_adiaeresis};
        QTest::newRow("space") << u"Space"_s << QList<int>{XKB_KEY_space};
        QTest::newRow("media") << u"Media Next"_s << QList<int>{XKB_KEY_XF86AudioNext};
        QTest::newRow("modifier only") << u"Meta"_s << QList<int>{XKB_KEY_Super_L};
        QTest::newRow("nothing") << QString() << QList<int>{};
    }
    void keysyms()
    {
        QFETCH(QString, text);
        QTEST(KeySender::keysyms(QKeySequence::fromString(text, QKeySequence::PortableText)), "keys");
    }

    void hotkey()
    {
        const QString control = hex(XKB_KEY_Control_L);
        const ActionEvent key = event(DesktopActions::Hotkey, {{u"keys"_s, u"Ctrl+C"_s}});
        actions->keyDown(key);
        const QStringList down{u'+' + control, u"+63"_s};
        QTRY_COMPARE(keys(), down); // the first press waits for the permission
        actions->keyUp(key);
        const QStringList whole = down + QStringList{u"-63"_s, u'-' + control};
        QTRY_COMPARE(keys(), whole);

        // A key that leaves the deck while pressed must not stay pressed in the app.
        actions->keyDown(key);
        actions->disappear(key);
        QTRY_COMPARE(keys(), whole + whole);
        actions->keyUp(key);
        actions->keyDown(key);
        actions.reset();
        QTRY_COMPARE(keys(), whole + whole + whole);
        QTest::qWait(50);
        QCOMPARE(keys().size(), 12);
        QCOMPARE(plasma->portal.sessions, 1);
    }

    void hotkeySwitch()
    {
        ActionEvent key = event(DesktopActions::HotkeySwitch, {{u"keys"_s, u"A"_s}, {u"keys2"_s, u"B"_s}});
        actions->keyDown(key);
        actions->keyUp(key);
        key.state = 1;
        actions->keyDown(key);
        actions->keyUp(key);
        QTRY_COMPARE(keys(), (QStringList{u"+61"_s, u"-61"_s, u"+62"_s, u"-62"_s}));
    }

    void permissionIsRemembered()
    {
        press(DesktopActions::Hotkey, {{u"keys"_s, u"A"_s}});
        QTRY_COMPARE(keys().size(), 2);
        QCOMPARE(plasma->portal.givenToken, QString());
        QFile file(dir->filePath(u"state/token"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), "token1");
        QCOMPARE(file.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());

        actions = std::make_unique<DesktopActions>(file.fileName());
        press(DesktopActions::Hotkey, {{u"keys"_s, u"A"_s}});
        QTRY_COMPARE(keys().size(), 4);
        QCOMPARE(plasma->portal.givenToken, u"token1"_s);
    }

    void permissionRefused()
    {
        inPlasma([this] {
            plasma->portal.agrees = false;
        });
        QSignalSpy feedback(actions.get(), &ActionBackend::feedbackRequested);
        QTest::ignoreMessage(QtWarningMsg, "Keys cannot be sent: Start was refused");
        press(DesktopActions::Hotkey, {{u"keys"_s, u"A"_s}});
        QTRY_COMPARE(feedback.size(), 1);
        QCOMPARE(feedback[0][0].toString(), u"context"_s);
        QCOMPARE(feedback[0][1].toBool(), false);
        QCOMPARE(keys(), QStringList());

        inPlasma([this] { // asks again next time
            plasma->portal.agrees = true;
        });
        press(DesktopActions::Hotkey, {{u"keys"_s, u"A"_s}});
        QTRY_COMPARE(keys().size(), 2);
    }

    void slowAnswerSendsNothing()
    {
        inPlasma([this] {
            plasma->portal.delay = 2100;
        });
        press(DesktopActions::Hotkey, {{u"keys"_s, u"A"_s}});
        QTRY_VERIFY(QFile::exists(dir->filePath(u"state/token"_s)));
        QTest::qWait(50);
        QCOMPARE(keys(), QStringList());
        press(DesktopActions::Hotkey, {{u"keys"_s, u"B"_s}});
        QTRY_COMPARE(keys(), (QStringList{u"+62"_s, u"-62"_s}));
    }

    void typeText()
    {
        press(DesktopActions::TypeText, {{u"text"_s, u"aÄ\n🙂"_s}, {u"enter"_s, true}});
        const QString enter = hex(XKB_KEY_Return);
        QTRY_COMPARE(keys(), (QStringList{u"+61"_s, u"-61"_s, u"+c4"_s, u"-c4"_s, u'+' + enter, u'-' + enter, u"+101f642"_s, u"-101f642"_s, u'+' + enter, u'-' + enter}));
    }

    void kdeShortcut()
    {
        const auto groups = Plasma::shortcutGroups();
        QCOMPARE(groups.size(), 2);
        QCOMPARE(groups[0].name, u"Audio Volume"_s);
        QCOMPARE(groups[1].id, u"kwin"_s);
        const auto shortcuts = Plasma::shortcuts(u"kwin"_s);
        QCOMPARE(shortcuts.size(), 2);
        QCOMPARE(shortcuts[0].name, u"Show Windows"_s);
        QCOMPARE(shortcuts[0].id, u"Expose"_s);
        QVERIFY(Plasma::shortcuts({}).isEmpty());

        press(DesktopActions::KdeShortcut, {{u"group"_s, u"kwin"_s}, {u"shortcut"_s, u"Overview"_s}});
        QTRY_COMPARE(ask<QStringList>([this] {
            return plasma->component.invoked;
        }), QStringList{u"Overview"_s});
    }

    void virtualDesktops()
    {
        const auto desktops = Plasma::virtualDesktops();
        QCOMPARE(desktops.size(), 2);
        QCOMPARE(desktops[1].id, u"id-games"_s);
        QCOMPARE(desktops[1].name, u"Games"_s);
        press(DesktopActions::VirtualDesktop, {});
        press(DesktopActions::VirtualDesktop, {{u"mode"_s, u"previous"_s}});
        press(DesktopActions::VirtualDesktop, {{u"mode"_s, u"goto"_s}, {u"target"_s, u"id-games"_s}});
        QTRY_COMPARE(ask<QString>([this] {
            return plasma->desktops.current;
        }), u"id-games"_s);
        QCOMPARE(plasma->kwin.log, (QStringList{u"next"_s, u"previous"_s}));
    }

    void activities()
    {
        const auto activities = Plasma::activities();
        QCOMPARE(activities.size(), 2);
        QCOMPARE(activities[0].name, u"Default"_s);
        press(DesktopActions::Activity, {});
        press(DesktopActions::Activity, {{u"mode"_s, u"goto"_s}, {u"target"_s, u"a2"_s}});
        QTRY_COMPARE(ask<QStringList>([this] {
            return plasma->activities.log;
        }), (QStringList{u"next"_s, u"a2"_s}));
    }

    void command()
    {
        const QString file = dir->filePath(u"it's done"_s);
        press(DesktopActions::RunCommand, {{u"command"_s, u"echo \"$HOME\" | tr a-z A-Z > \"%1\""_s.arg(file)}});
        const auto content = [&file] {
            QFile written(file);
            return written.open(QIODevice::ReadOnly) ? QString::fromUtf8(written.readAll()).trimmed() : QString();
        };
        QTRY_COMPARE(content(), qEnvironmentVariable("HOME").toUpper());
    }

    void incompleteSettings_data()
    {
        QTest::addColumn<QString>("action");
        for (const QLatin1StringView action : {DesktopActions::LaunchApp, DesktopActions::OpenFile, DesktopActions::OpenWebsite, DesktopActions::RunCommand,
                                               DesktopActions::Hotkey, DesktopActions::TypeText, DesktopActions::KdeShortcut}) {
            QTest::newRow(action.data()) << QString(action);
        }
    }
    void incompleteSettings()
    {
        QFETCH(QString, action);
        QSignalSpy feedback(actions.get(), &ActionBackend::feedbackRequested);
        actions->keyDown(event(QLatin1StringView(action.toLatin1()), {}));
        QCOMPARE(feedback.size(), 1);
        QCOMPARE(feedback[0][1].toBool(), false);
        QCOMPARE(plasma->portal.sessions, 0);
    }

    void keysShowTheirSettings()
    {
        QSignalSpy title(actions.get(), &ActionBackend::titleRequested);
        QSignalSpy image(actions.get(), &ActionBackend::imageRequested);
        actions->appear(event(DesktopActions::Hotkey, {{u"keys"_s, u"Ctrl+Alt+T"_s}}));
        QCOMPARE(title.takeLast()[1].toString(), u"Ctrl+Alt+T"_s);
        actions->settingsEdited(event(DesktopActions::OpenFile, {{u"path"_s, dir->path()}}));
        QCOMPARE(title.takeLast()[1].toString(), QFileInfo(dir->path()).fileName());
        QCOMPARE(image.takeLast()[1].toString(), u"icon:tabler-folder"_s);
        actions->appear(event(DesktopActions::VirtualDesktop, {{u"mode"_s, u"goto"_s}, {u"name"_s, u"Games"_s}}));
        QCOMPARE(title.takeLast()[1].toString(), u"Games"_s);
        QCOMPARE(image.takeLast()[1].toString(), QString());
        actions->appear(event(DesktopActions::VirtualDesktop, {{u"mode"_s, u"previous"_s}}));
        QCOMPARE(image.takeLast()[1].toString(), u"icon:tabler-chevron-left"_s);
    }
};

QTEST_MAIN(TestDesktopActions)

#include "tst_desktopactions.moc"
