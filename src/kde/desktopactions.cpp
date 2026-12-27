// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/desktopactions.h"

#include "kde/desktoplink.h"
#include "kde/installedapps.h"
#include "kde/plasma.h"
#include "kde/windowsapp.h"

#include <KIO/ApplicationLauncherJob>
#include <KIO/CommandLauncherJob>
#include <KIO/OpenUrlJob>
#include <KLocalizedString>

#include <QDesktopServices>
#include <QDir>
#include <QMimeDatabase>
#include <QProcess>

using namespace Qt::StringLiterals;

namespace
{
ActionDefinition define(QLatin1StringView uuid, const QString &name, const QString &icon, const QString &tooltip)
{
    ActionDefinition action;
    action.uuid = uuid;
    action.name = name;
    action.icon = "icon:"_L1 + icon;
    action.tooltip = tooltip;
    action.states = {StateDefinition{.image = action.icon}};
    return action;
}

/** Accepts a path as the user would type it. */
QUrl fileUrl(const QString &text)
{
    if (text.startsWith("~/"_L1) || text == "~"_L1) {
        return QUrl::fromLocalFile(QDir::homePath() + text.sliced(1));
    }
    return QUrl::fromUserInput(text, QDir::homePath(), QUrl::AssumeLocalFile);
}

/** The key combination for a state. A plain hotkey has only the first. */
QKeySequence keysOf(const QJsonObject &settings, int state)
{
    return QKeySequence::fromString(settings[state == 1 ? "keys2"_L1 : "keys"_L1].toString(), QKeySequence::PortableText);
}

}

DesktopActions::DesktopActions(const QString &keyToken, QObject *parent)
    : ActionBackend(parent)
    , m_keys(keyToken)
    , m_windows(this)
{
    connect(&m_keys, &KeySender::refused, this, [this] {
        Q_EMIT feedbackRequested(m_lastTyped, false);
    });
}

DesktopActions::~DesktopActions()
{
    const QStringList contexts = m_held.keys();
    for (const QString &context : contexts) {
        releaseKeys(context);
    }
}

QString DesktopActions::id() const
{
    return u"kachel.desktop"_s;
}

QString DesktopActions::category() const
{
    return i18nc("category of actions", "Desktop");
}

QString DesktopActions::categoryIcon() const
{
    return u"icon:tabler-device-desktop"_s;
}

QList<ActionDefinition> DesktopActions::actions() const
{
    ActionDefinition hotkeys = define(HotkeySwitch, i18n("Hotkey Switch"), u"tabler-arrows-exchange"_s, i18n("Changes between two key combinations with every press"));
    hotkeys.states[0].name = i18nc("state of a key", "First hotkey is next");
    hotkeys.states.append(StateDefinition{.image = hotkeys.icon, .name = i18nc("state of a key", "Second hotkey is next")});
    ActionDefinition windows = define(Windows, i18n("Windows"), u"tabler-app-window"_s, i18n("Shows all open windows. Press one to bring it to the front, and again to minimize it."));
    windows.opensView = true;
    // The app in front may want to know how long, such as for push to talk.
    ActionDefinition hotkey = define(Hotkey, i18n("Hotkey"), u"tabler-keyboard"_s, i18n("Presses a key combination in the app in front, for as long as you hold the key"));
    hotkey.actsOnPress = true;
    hotkeys.actsOnPress = true;
    // Left out of the list where the desktop has no such thing. Keys that have them already stay.
    ActionDefinition shortcut = define(KdeShortcut, i18n("KDE Shortcut"), u"tabler-command"_s, i18n("Does what a global shortcut does, even if no key is assigned to it"));
    ActionDefinition desktop = define(VirtualDesktop, i18n("Virtual Desktop"), u"tabler-layout-dashboard"_s, i18n("Changes to another virtual desktop"));
    ActionDefinition activity = define(Activity, i18n("Activity"), u"tabler-stack-2"_s, i18n("Changes to another activity"));
    shortcut.visible = activity.visible = Plasma::isRunning();
    windows.visible = desktop.visible = Plasma::isRunning() || DesktopLink::instance();
    ActionDefinition text = define(TypeText, i18n("Type Text"), u"tabler-cursor-text"_s, i18n("Types a text into the app in front"));
    hotkey.visible = hotkeys.visible = text.visible = KeySender::isSupported();
    ActionDefinition launch = define(LaunchApp, i18n("Start App"), u"tabler-apps"_s, i18n("Starts an app or a Steam game"));
    launch.visible = InstalledApps::isSupported();
    return {
        launch,
        define(OpenFile, i18n("Open File or Folder"), u"tabler-file"_s, i18n("Opens a file or folder with its usual app")),
        define(OpenWebsite, i18n("Open Website"), u"tabler-world"_s, i18n("Opens an address in the browser")),
        define(RunCommand, i18n("Run Command"), u"tabler-terminal-2"_s, i18n("Runs a command line in the background")),
        hotkey,
        hotkeys,
        text,
        shortcut,
        desktop,
        activity,
        windows,
    };
}

QUrl DesktopActions::settingsComponent(const QString &action) const
{
    static const QHash<QString, QString> components{
        {LaunchApp, u"LaunchApp"_s},
        {OpenFile, u"OpenFile"_s},
        {OpenWebsite, u"Website"_s},
        {RunCommand, u"Command"_s},
        {Hotkey, u"Hotkey"_s},
        {HotkeySwitch, u"HotkeySwitch"_s},
        {TypeText, u"Text"_s},
        {KdeShortcut, u"KdeShortcut"_s},
        {VirtualDesktop, u"VirtualDesktop"_s},
        {Activity, u"Activity"_s},
    };
    const QString name = components.value(action);
    return name.isEmpty() ? QUrl() : QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/%1Settings.qml"_s.arg(name));
}

void DesktopActions::appear(const ActionEvent &event)
{
    refresh(event);
}

void DesktopActions::settingsEdited(const ActionEvent &event)
{
    releaseKeys(event.context);
    refresh(event);
}

void DesktopActions::refresh(const ActionEvent &event)
{
    QString icon;
    QString title;
    if (event.action == LaunchApp) {
        if (const QString app = event.settings["app"_L1].toString(); !app.isEmpty()) {
            icon = InstalledApps::find(app).icon;
        }
    } else if (event.action == OpenFile) {
        if (const QString path = event.settings["path"_L1].toString(); !path.isEmpty()) {
            const QUrl url = fileUrl(path);
            const QMimeType type = QMimeDatabase().mimeTypeForUrl(url);
            icon = type.inherits(u"inode/directory"_s) ? u"tabler-folder"_s : type.iconName();
            title = url.fileName();
        }
    } else if (event.action == Hotkey) {
        title = keysOf(event.settings, 0).toString(QKeySequence::NativeText);
    } else if (event.action == HotkeySwitch) {
        for (const int state : {0, 1}) {
            Q_EMIT titleRequested(event.context, keysOf(event.settings, state).toString(QKeySequence::NativeText), state);
        }
        return;
    } else if (event.action == KdeShortcut) {
        title = event.settings["name"_L1].toString();
    } else if (event.action == VirtualDesktop || event.action == Activity) {
        const QString mode = event.settings["mode"_L1].toString();
        if (mode == "goto"_L1) {
            title = event.settings["name"_L1].toString();
        } else {
            icon = mode == "previous"_L1 ? u"tabler-chevron-left"_s : u"tabler-chevron-right"_s;
        }
    } else {
        return;
    }
    Q_EMIT imageRequested(event.context, icon.isEmpty() ? QString() : "icon:"_L1 + icon, -1);
    Q_EMIT titleRequested(event.context, title, -1);
}

void DesktopActions::disappear(const ActionEvent &event)
{
    // Or the key would stay pressed in the other app for good.
    releaseKeys(event.context);
}

void DesktopActions::releaseKeys(const QString &context)
{
    if (const QList<int> keys = m_held.take(context); !keys.isEmpty()) {
        m_keys.release(keys);
    }
}

void DesktopActions::keyUp(const ActionEvent &event)
{
    releaseKeys(event.context);
}

void DesktopActions::viewKeyDown(const QString &context, const QString &key)
{
    m_apps.press(context, key);
}

void DesktopActions::viewKeyUp(const QString &context)
{
    m_apps.release(context);
}

bool DesktopActions::viewBack(const QString &context)
{
    return m_apps.back(context);
}

void DesktopActions::viewClosed(const QString &context)
{
    m_apps.close(context);
    if (m_apps.isEmpty()) {
        m_windows.stop();
    }
}

void DesktopActions::keyDown(const ActionEvent &event)
{
    if (event.action == Windows) {
        m_apps.open<WindowsApp>(event, &m_windows);
        if (!m_apps.isEmpty()) {
            m_windows.start();
        }
        return;
    }
    const QString context = event.context;
    const auto alert = [this, context] {
        Q_EMIT feedbackRequested(context, false);
    };
    const auto start = [&](KJob *job) {
        connect(job, &KJob::result, this, [alert, job] {
            if (job->error()) {
                alert();
            }
        });
        job->start();
    };

    if (event.action == LaunchApp) {
        const QString app = event.settings["app"_L1].toString();
#ifdef KACHEL_LINUX_DESKTOP
        if (const KService::Ptr service = InstalledApps::service(app)) {
            start(new KIO::ApplicationLauncherJob(service));
        } else if (app.startsWith("steam_app_"_L1)) {
            start(new KIO::OpenUrlJob(QUrl("steam://rungameid/"_L1 + app.sliced(10))));
        } else {
            alert();
        }
#else
        if (!InstalledApps::start(app)) {
            alert();
        }
#endif
    } else if (event.action == OpenFile) {
        const QUrl url = fileUrl(event.settings["path"_L1].toString());
        if (url.isEmpty()) {
            alert();
            return;
        }
        // Never runs programs: that is what the other actions are for.
#ifdef KACHEL_LINUX_DESKTOP
        start(new KIO::OpenUrlJob(url));
#else
        if (!QDesktopServices::openUrl(url)) {
            alert();
        }
#endif
    } else if (event.action == OpenWebsite) {
        const QUrl url = QUrl::fromUserInput(event.settings["url"_L1].toString());
        const bool web = url.scheme() == "http"_L1 || url.scheme() == "https"_L1;
        if (!web || !QDesktopServices::openUrl(url)) {
            alert();
        }
    } else if (event.action == RunCommand) {
        const QString command = event.settings["command"_L1].toString();
        if (command.trimmed().isEmpty()) {
            alert();
            return;
        }
#ifdef Q_OS_WIN
        QProcess shell;
        shell.setProgram(u"cmd.exe"_s);
        shell.setNativeArguments("/d /s /c \""_L1 + command + u'"'); // cmd has rules of its own for quotes
        shell.setWorkingDirectory(QDir::homePath());
        shell.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
            arguments->flags |= 0x08000000; // CREATE_NO_WINDOW
        });
        if (!shell.startDetached()) {
            alert();
        }
#else
        auto *job = new KIO::CommandLauncherJob(u"/bin/sh"_s, {u"-c"_s, command});
        job->setWorkingDirectory(QDir::homePath());
        start(job);
#endif
    } else if (event.action == Hotkey || event.action == HotkeySwitch) {
        const QList<int> keys = KeySender::keysyms(keysOf(event.settings, event.action == HotkeySwitch ? event.state : 0));
        if (keys.isEmpty()) {
            alert();
            return;
        }
        m_lastTyped = context;
        m_held.insert(context, keys);
        m_keys.press(keys);
    } else if (event.action == TypeText) {
        const QString text = event.settings["text"_L1].toString();
        if (text.isEmpty()) {
            alert();
            return;
        }
        m_lastTyped = context;
        m_keys.type(event.settings["enter"_L1].toBool() ? text + u'\n' : text);
    } else if (event.action == KdeShortcut) {
        const QString shortcut = event.settings["shortcut"_L1].toString();
        shortcut.isEmpty() ? alert() : Plasma::invokeShortcut(event.settings["group"_L1].toString(), shortcut);
    } else if (event.action == VirtualDesktop) {
        const QString mode = event.settings["mode"_L1].toString();
        if (mode == "goto"_L1) {
            Plasma::switchDesktop(event.settings["target"_L1].toString());
        } else {
            mode == "previous"_L1 ? Plasma::previousDesktop() : Plasma::nextDesktop();
        }
    } else if (event.action == Activity) {
        const QString mode = event.settings["mode"_L1].toString();
        if (mode == "goto"_L1) {
            Plasma::switchActivity(event.settings["target"_L1].toString());
        } else {
            mode == "previous"_L1 ? Plasma::previousActivity() : Plasma::nextActivity();
        }
    }
}
