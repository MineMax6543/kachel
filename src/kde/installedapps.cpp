// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/installedapps.h"

#ifdef KACHEL_LINUX_DESKTOP
#include <KApplicationTrader>
#include <KService>
#else
#include "portable/systemapps.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QHash>
#include <QSettings>
#include <QUrl>
#endif

#include <QCollator>
#include <QDeadlineTimer>
#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
QString withoutSuffix(QString id)
{
    if (id.endsWith(".desktop"_L1)) {
        id.chop(8);
    }
    return id;
}

/** The values of all entries named @p key in one of Steam's text files. */
QStringList steamValues(const QString &path, const QString &key)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024) {
        return {};
    }
    const QRegularExpression entry(u"\"%1\"\\s+\"((?:[^\"\\\\]|\\\\.)*)\""_s.arg(key), QRegularExpression::CaseInsensitiveOption);
    QStringList values;
    const QString text = QString::fromUtf8(file.readAll());
    for (const QRegularExpressionMatch &match : entry.globalMatch(text)) {
        values.append(match.captured(1).replace(uR"(\")"_s, u"\""_s).replace(uR"(\\)"_s, uR"(\)"_s));
    }
    return values;
}

#ifdef KACHEL_LINUX_DESKTOP
/**
 * The desktop files themselves. Older versions of KService know only apps that a menu file lists,
 * and GNOME on Debian and Ubuntu has no such file.
 */
const KService::List &desktopFiles()
{
    static KService::List services;
    static QDeadlineTimer fresh;
    if (!fresh.hasExpired()) {
        return services;
    }
    services.clear();
    QSet<QString> seen; // the folders of the user come first
    const QStringList folders = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    for (const QString &folder : folders) {
        QDirIterator files(folder, {u"*.desktop"_s}, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (files.hasNext()) {
            const QString path = files.next();
            if (seen.contains(files.fileName())) {
                continue;
            }
            seen.insert(files.fileName());
            const KService::Ptr service(new KService(path));
            if (service->isValid() && !service->isDeleted()) {
                services.append(service);
            }
        }
    }
    fresh.setRemainingTime(60'000);
    return services;
}

template<typename Filter>
KService::List query(Filter filter)
{
    if (!KService::allServices().isEmpty()) {
        return KApplicationTrader::query(filter);
    }
    KService::List found;
    std::ranges::copy_if(desktopFiles(), std::back_inserter(found), filter);
    return found;
}
#else
/** Asked for on every change of a key, so it is not read from the system each time. */
const QList<InstalledApps::Info> &systemApps()
{
    static QList<InstalledApps::Info> apps;
    static QDeadlineTimer fresh;
    if (fresh.hasExpired()) {
        apps = SystemApps::all();
        fresh.setRemainingTime(60'000);
    }
    return apps;
}
#endif

QString steamFolder()
{
#ifdef Q_OS_WIN
    return QSettings(uR"(HKEY_CURRENT_USER\Software\Valve\Steam)"_s, QSettings::NativeFormat).value("SteamPath").toString();
#else
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Steam"_L1;
#endif
}

const QList<InstalledApps::Info> &knownSteamGames()
{
    // Read once per minute at most: this is asked for on every change of the active window.
    static QList<InstalledApps::Info> games;
    static QDeadlineTimer fresh;
    if (fresh.hasExpired()) {
        games = InstalledApps::steamGames(steamFolder());
#ifndef KACHEL_LINUX_DESKTOP
        for (InstalledApps::Info &game : games) {
            game.icon = u"tabler-apps"_s; // Steam installs its icons on Linux only
        }
#endif
        fresh.setRemainingTime(60'000);
    }
    return games;
}
}

QList<InstalledApps::Info> InstalledApps::steamGames(const QString &steam)
{
    QList<Info> games;
    QStringList libraries = steamValues(steam + "/steamapps/libraryfolders.vdf"_L1, u"path"_s);
    libraries.prepend(steam);
    libraries.removeDuplicates();
    static const QRegularExpression tool(u"^(Proton|Steam Linux Runtime|Steamworks Common)"_s);
    for (const QString &library : std::as_const(libraries)) {
        const QDir dir(library + "/steamapps"_L1);
        const QStringList manifests = dir.entryList({u"appmanifest_*.acf"_s}, QDir::Files);
        for (const QString &manifest : manifests) {
            const QString number = manifest.sliced(12).chopped(4);
            const QString name = steamValues(dir.filePath(manifest), u"name"_s).value(0);
            if (!name.isEmpty() && !tool.match(name).hasMatch()) {
                games.append({"steam_app_"_L1 + number, name, "steam_icon_"_L1 + number});
            }
        }
    }
    return games;
}

#ifdef KACHEL_LINUX_DESKTOP
bool InstalledApps::isSupported()
{
    return true;
}

KService::Ptr InstalledApps::service(const QString &id)
{
    if (const KService::Ptr service = KService::serviceByDesktopName(id); service || !KService::allServices().isEmpty()) {
        return service;
    }
    const auto found = std::ranges::find_if(desktopFiles(), [&id](const KService::Ptr &service) {
        return service->desktopEntryName().compare(id, Qt::CaseInsensitive) == 0;
    });
    return found == desktopFiles().end() ? KService::Ptr() : *found;
}
#else
bool InstalledApps::isSupported()
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return true;
#else
    return false;
#endif
}

QString InstalledApps::keepIcon(const QString &id, const QImage &image)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/kachel/apps/"_L1;
    const QString file = folder + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex()) + ".png"_L1;
    return !image.isNull() && QDir().mkpath(folder) && image.save(file) ? file : QString();
}

bool InstalledApps::start(const QString &id)
{
    if (id.startsWith("steam_app_"_L1)) {
        return QDesktopServices::openUrl(QUrl("steam://rungameid/"_L1 + id.sliced(10)));
    }
    return !id.isEmpty() && SystemApps::start(id);
}
#endif

QString InstalledApps::icon(const Info &app)
{
#ifndef KACHEL_LINUX_DESKTOP
    if (app.icon.isEmpty()) {
        static QHash<QString, QString> known;
        auto icon = known.find(app.id);
        if (icon == known.end()) {
            icon = known.insert(app.id, SystemApps::icon(app.id));
        }
        return icon->isEmpty() ? u"tabler-apps"_s : *icon;
    }
#endif
    return app.icon;
}

QList<InstalledApps::Info> InstalledApps::all()
{
#ifdef KACHEL_LINUX_DESKTOP
    QList<Info> apps;
    const KService::List services = query([](const KService::Ptr &service) {
        return !service->noDisplay() && service->isApplication();
    });
    for (const KService::Ptr &service : services) {
        apps.append({service->desktopEntryName(), service->name(), service->icon()});
    }
#else
    QList<Info> apps = systemApps();
#endif
    // Steam can put its games into the start menu itself.
    QSet<QString> names;
    for (const Info &app : std::as_const(apps)) {
        names.insert(app.name);
    }
    std::ranges::copy_if(knownSteamGames(), std::back_inserter(apps), [&names](const Info &game) {
        return !names.contains(game.name);
    });
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::ranges::sort(apps, [&collator](const Info &a, const Info &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return apps;
}

InstalledApps::Info InstalledApps::find(const QString &id)
{
    const auto game = std::ranges::find(knownSteamGames(), id, &Info::id);
    if (game != knownSteamGames().end()) {
        return *game;
    }
#ifdef KACHEL_LINUX_DESKTOP
    const KService::Ptr service = InstalledApps::service(id);
    return service ? Info{service->desktopEntryName(), service->name(), service->icon()} : Info{id, id, u"application-x-executable"_s};
#else
    const auto app = std::ranges::find(systemApps(), id, &Info::id);
    return app == systemApps().end() ? Info{id, id, u"tabler-apps"_s} : Info{id, app->name, icon(*app)};
#endif
}

QStringList InstalledApps::idsForWindow(const QString &appId, const QString &windowClass)
{
    QStringList ids;
    if (!appId.isEmpty()) {
        ids.append(withoutSuffix(appId.section(u'/', -1)));
    }
    if (!windowClass.isEmpty()) {
        ids.append(windowClass);
        ids.append(windowClass.toLower()); // X11 apps like to start it with a capital
#ifdef KACHEL_LINUX_DESKTOP
        const QString game = windowClass.startsWith("steam_app_"_L1) ? "rungameid/"_L1 + windowClass.sliced(10) : QString();
        const KService::List services = query([&](const KService::Ptr &service) {
            return service->property<QString>(u"StartupWMClass"_s).compare(windowClass, Qt::CaseInsensitive) == 0 //
                || (!game.isEmpty() && service->exec().endsWith(game));
        });
        for (const KService::Ptr &service : services) {
            ids.append(service->desktopEntryName());
        }
#endif
    }
    ids.removeDuplicates();
    return ids;
}
