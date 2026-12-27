// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions/deckactions.h"
#include "actions/multiactions.h"
#include "app/mainwindow.h"
#include "app/screendeck.h"
#include "core/deckmanager.h"
#include "device/fakedevice.h"
#include "kde/desktopactions.h"
#include "kde/mediaactions.h"
#include "kde/soundactions.h"
#include "kde/timeractions.h"
#include "pluginhost/pluginhost.h"
#include "ui/app.h"
#include "ui/desktop.h"
#include "version.h"

#ifdef KACHEL_LINUX_DESKTOP
#include "app/desktopcolors.h"
#include "kde/activewindow.h"
#include "kde/idlewatch.h"
#include "kde/pulsemixer.h"
#include "kde/systemactions.h"

#include <KDBusService>
#include <KSignalHandler>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>

#include <csignal>
#else
#include "portable/presence.h"
#include "portable/singleinstance.h"
#include "portable/systemmixer.h"
#endif

#include <KAboutData>
#include <KCrash>
#include <KIconTheme>
#include <KLocalizedString>
#include <KStatusNotifierItem>
#include <KStyleManager>

#include <QApplication>
#include <QCommandLineParser>
#include <QMenu>
#include <QFileInfo>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QtQml/qqmlextensionplugin.h>
#include <QtWebEngineQuick>

Q_IMPORT_QML_PLUGIN(org_kachel_uiPlugin)

using namespace Qt::StringLiterals;

namespace
{
PluginHost::Paths pluginPaths()
{
    const auto below = [](QStandardPaths::StandardLocation location, QLatin1StringView folder) {
        return QStandardPaths::writableLocation(location) + "/kachel/"_L1 + folder;
    };
    return {
        .plugins = below(QStandardPaths::GenericDataLocation, "plugins"_L1),
#ifdef Q_OS_WIN
        .settings = below(QStandardPaths::GenericConfigLocation, "plugin-settings"_L1), // the same place as above there
#else
        .settings = below(QStandardPaths::GenericConfigLocation, "plugins"_L1),
#endif
        .logs = below(QStandardPaths::GenericStateLocation, "logs"_L1),
        // Next to the app when it runs from its build folder.
        .webHost = QStandardPaths::findExecutable(u"kachel-webplugin"_s, {QCoreApplication::applicationDirPath(), QStringLiteral(KACHEL_LIBEXEC_DIR)}),
    };
}
}

#ifdef KACHEL_LINUX_DESKTOP
static void notify(const QString &title, const QString &text)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s, u"org.freedesktop.Notifications"_s, u"Notify"_s);
    const QVariantMap hints{{u"desktop-entry"_s, u"org.kachel.kachel"_s}, {u"sound-name"_s, u"alarm-clock-elapsed"_s}};
    message << i18nc("@title", "Kachel") << 0U << u"kachel"_s << title << text.toHtmlEscaped() << QStringList() << hints << -1;
    QDBusConnection::sessionBus().asyncCall(message);
}

/**
 * A package that brings its own libraries has their files in a folder of its own, too, such as colors.
 * It comes last, so nothing changes for the apps that Kachel starts.
 */
static void addOwnFiles()
{
    const QString own = QFileInfo(QStringLiteral(KACHEL_DATA_DIR)).path();
    const QStringList known = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    if (!known.contains(own) && QFileInfo::exists(own + "/color-schemes"_L1)) {
        const QStringList all = known.sliced(1) << own; // the first is the user's
        qputenv("XDG_DATA_DIRS", QFile::encodeName(all.join(u':')));
    }
}

#endif

int main(int argc, char **argv)
{
#ifdef KACHEL_LINUX_DESKTOP
    addOwnFiles();
#else
    // Asking for a bus would start one on Windows, which then runs on for good.
    qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
#endif
    KIconTheme::initTheme();
    QtWebEngineQuick::initialize(); // only prepares; the browser starts with the first settings page
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("kachel");
    // Other desktops have neither the style of Plasma nor its colors.
    KStyleManager::initStyle();
#ifdef KACHEL_LINUX_DESKTOP
    const DesktopColors colors;
#endif

    KAboutData about(u"kachel"_s,
                     i18nc("@title", "Kachel"),
                     QStringLiteral(KACHEL_VERSION),
                     i18n("Deck controller"),
                     KAboutLicense::GPL_V3);
    about.setOrganizationDomain("kachel.org");
    about.setDesktopFileName(u"org.kachel.kachel"_s);
    KAboutData::setApplicationData(about);
    KCrash::initialize();
    QApplication::setWindowIcon(QIcon::fromTheme(u"kachel"_s, QIcon(u":/kachel.svg"_s)));
    QApplication::setQuitOnLastWindowClosed(false);
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(u"org.kde.desktop"_s);
    }

    QCommandLineParser parser;
    const QCommandLineOption background(u"background"_s, i18n("Start in the system tray without opening the window."));
    const QCommandLineOption virtualDeck(u"virtual-deck"_s, i18n("Use a simulated deck instead of a real one."));
    const QCommandLineOption deckModel(u"model"_s, i18n("Which deck to simulate: %1.", FakeDevice::models().join(u", "_s)), i18nc("kind of deck", "model"), u"xl"_s);
    const QCommandLineOption screenDeck(u"screen-deck"_s, i18n("Show the deck above all windows, or hide it again."));
    parser.addOptions({background, virtualDeck, deckModel, screenDeck});
    parser.addPositionalArgument(u"address"_s, i18n("A plugin, profile or icon pack to install, or a streamdeck:// address for a plugin."), u"[address]"_s);
    about.setupCommandLine(&parser);
    parser.process(app);
    if (!FakeDevice::models().contains(parser.value(deckModel))) {
        qCritical().noquote() << i18n("There is no model “%1”. Choose one of: %2", parser.value(deckModel), FakeDevice::models().join(u", "_s));
        return 1;
    }
    about.processCommandLine(&parser);

    // A second start only brings up the window of the first.
#ifdef KACHEL_LINUX_DESKTOP
    KDBusService service(KDBusService::Unique);
    PulseMixer mixer;
#else
    SingleInstance service;
    if (!service.isFirst()) {
        return 0;
    }
    SystemMixer mixer;
#endif
    Desktop::setMixer(&mixer);
    ActionRegistry registry;
    auto timers = std::make_unique<TimerActions>();
    TimerActions *const timer = timers.get();
    registry.add(std::make_unique<DeckActions>());
    registry.add(std::make_unique<MultiActions>());
    registry.add(std::make_unique<DesktopActions>(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/kachel/keyboard-permission"_L1));
    registry.add(std::make_unique<MediaActions>(&mixer));
#ifdef KACHEL_LINUX_DESKTOP
    registry.add(std::make_unique<SystemActions>());
#endif
    registry.add(std::make_unique<SoundActions>());
    registry.add(std::move(timers));
    ProfileStore store(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/kachel"_s);
    // Outlives the decks, so that plugins hear about their keys going away. The actions of
    // plugins must be known before a deck shows its first page.
    PluginHost plugins(&registry, pluginPaths());
    plugins.load();
    DeckManager decks(&store, &registry);
    plugins.setDecks(&decks);
    if (parser.isSet(virtualDeck)) {
        decks.addVirtualDeck(parser.value(deckModel));
    } else {
        decks.start();
    }

    plugins.start();

    App controller(&decks, &registry, &store, &plugins);
    // Next to the app when it runs from its build folder.
    controller.icons()->library()->setFolders(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/kachel/iconpacks"_L1,
                                              {QCoreApplication::applicationDirPath() + "/iconpacks"_L1,
#ifdef KACHEL_LINUX_DESKTOP
                                               QStringLiteral(KACHEL_DATA_DIR "/iconpacks")});
#else
                                               // The user decides where the app is.
                                               QCoreApplication::applicationDirPath() + "/data/kachel/iconpacks"_L1,
                                               QCoreApplication::applicationDirPath() + "/../share/kachel/iconpacks"_L1,
                                               QCoreApplication::applicationDirPath() + "/../Resources/kachel/iconpacks"_L1});
#endif
#ifdef KACHEL_LINUX_DESKTOP
    ActiveWindow activeWindow;
    QObject::connect(&activeWindow, &ActiveWindow::changed, &controller, &App::setActiveApp);
    activeWindow.start();
    IdleWatch idleWatch;
    QObject::connect(&idleWatch, &IdleWatch::awayChanged, &decks, &DeckManager::setAway);
    QObject::connect(&idleWatch, &IdleWatch::lockedChanged, &decks, &DeckManager::setLocked);
    idleWatch.start();
#else
    Presence presence;
    QObject::connect(&presence, &Presence::appChanged, &controller, [&controller](const QString &app) {
        controller.setActiveApp(app, {});
    });
    QObject::connect(&presence, &Presence::awayChanged, &decks, &DeckManager::setAway);
    QObject::connect(&presence, &Presence::lockedChanged, &decks, &DeckManager::setLocked);
    QObject::connect(&presence, &Presence::wokeUp, &decks, [&decks] {
        decks.prepareForSleep(false);
    });
    presence.start();
#endif
    MainWindow window;
    ScreenDeck deckOnScreen;
    QObject::connect(&deckOnScreen, &ScreenDeck::visibleChanged, &controller, [&controller](bool visible) {
        if (!visible) {
            controller.setOnScreen(false);
        }
    });
    // Returns whether there was an address that needs no window.
    const auto openAddress = [&](const QStringList &addresses, const QString &folder) {
        const QUrl url = addresses.isEmpty() ? QUrl() : QUrl::fromUserInput(addresses.first(), folder, QUrl::AssumeLocalFile);
        if (url.scheme() == "streamdeck"_L1) {
            plugins.openDeepLink(url);
            return true;
        }
        if (PluginPanel::isPluginFile(url)) {
            controller.plugins()->open(url);
        } else if (App::isProfileFile(url)) {
            controller.importProfiles(url);
        } else if (IconModel::isIconPackFile(url)) {
            controller.addIconPack(url);
        }
        return false;
    };
    QObject::connect(&service, &std::remove_reference_t<decltype(service)>::activateRequested, &window, [&](const QStringList &arguments, const QString &folder) {
        QCommandLineParser again;
        again.addOptions({background, virtualDeck, deckModel, screenDeck});
        again.addPositionalArgument(u"address"_s, {});
        again.parse(arguments);
        if (again.isSet(screenDeck)) {
            deckOnScreen.setVisible(!deckOnScreen.isVisible());
        } else if (!openAddress(again.positionalArguments(), folder)) {
            window.show();
        }
    });

    // Quitting properly lets the deck return to its logo instead of showing dead keys.
#ifdef KACHEL_LINUX_DESKTOP
    KSignalHandler::self()->watchSignal(SIGINT);
    KSignalHandler::self()->watchSignal(SIGTERM);
    QObject::connect(KSignalHandler::self(), &KSignalHandler::signalReceived, &app, &QCoreApplication::quit);
#endif

    auto *menu = new QMenu; // the tray icon takes ownership
    menu->addAction(QIcon::fromTheme(u"tabler-layout-grid"_s), i18nc("@action:inmenu", "Open Kachel"), &window, &MainWindow::show);
    menu->addAction(QIcon::fromTheme(u"tabler-settings"_s), i18nc("@action:inmenu", "Settings…"), &window, [&window, &controller] {
        window.show();
        controller.showSettings();
    });
    if (ScreenDeck::isSupported()) {
        QAction *onScreen = menu->addAction(i18nc("@option:check", "Show Deck on Screen"), &deckOnScreen, &ScreenDeck::setVisible);
        onScreen->setCheckable(true);
        QObject::connect(&deckOnScreen, &ScreenDeck::visibleChanged, onScreen, &QAction::setChecked);
    }
    QAction *autostart = menu->addAction(i18nc("@option:check", "Start at Login"), &controller, &App::setAutostart);
    autostart->setCheckable(true);
    QObject::connect(menu, &QMenu::aboutToShow, autostart, [autostart] {
        autostart->setChecked(App::autostart());
    });
    menu->addAction(QIcon::fromTheme(u"tabler-logout"_s), i18nc("@action:inmenu", "Quit"), &app, &QCoreApplication::quit);
    KStatusNotifierItem tray(u"kachel"_s);
    tray.setCategory(KStatusNotifierItem::Hardware);
    tray.setStatus(KStatusNotifierItem::Active);
    tray.setTitle(about.displayName());
    tray.setToolTipTitle(about.displayName());
    tray.setIconByPixmap(QApplication::windowIcon());
    tray.setStandardActionsEnabled(false);
    tray.setContextMenu(menu);
    QObject::connect(&tray, &KStatusNotifierItem::activateRequested, &window, &MainWindow::toggle);

    QObject::connect(timer, &TimerActions::finished, &decks, [&](const QString &context, const QString &name, const QString &device) {
        if (!decks.isDeleted(context, device)) {
            const QString title = i18nc("@title of a notification", "Time Is Up");
            const QString text = name.trimmed().isEmpty() ? i18n("A timer on your deck has ended.") : name.simplified();
#ifdef KACHEL_LINUX_DESKTOP
            notify(title, text);
#else
            tray.showMessage(title, text, u"kachel"_s);
#endif
        }
    });

    const bool handled = openAddress(parser.positionalArguments(), QDir::currentPath());
    if (parser.isSet(screenDeck)) {
        deckOnScreen.setVisible(true);
    } else if (!parser.isSet(background) && !handled) {
        window.show();
    }
    return app.exec();
}
