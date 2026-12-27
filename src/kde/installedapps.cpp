// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/installedapps.h"

#include <KApplicationTrader>
#include <KService>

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

const QList<InstalledApps::Info> &knownSteamGames()
{
    // Read once per minute at most: this is asked for on every change of the active window.
    static QList<InstalledApps::Info> games;
    static QDeadlineTimer fresh;
    if (fresh.hasExpired()) {
        games = InstalledApps::steamGames(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Steam"_L1);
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

QList<InstalledApps::Info> InstalledApps::all()
{
    QList<Info> apps;
    const KService::List services = query([](const KService::Ptr &service) {
        return !service->noDisplay() && service->isApplication();
    });
    for (const KService::Ptr &service : services) {
        apps.append({service->desktopEntryName(), service->name(), service->icon()});
    }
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
    const KService::Ptr service = InstalledApps::service(id);
    return service ? Info{service->desktopEntryName(), service->name(), service->icon()} : Info{id, id, u"application-x-executable"_s};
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
        const QString game = windowClass.startsWith("steam_app_"_L1) ? "rungameid/"_L1 + windowClass.sliced(10) : QString();
        const KService::List services = query([&](const KService::Ptr &service) {
            return service->property<QString>(u"StartupWMClass"_s).compare(windowClass, Qt::CaseInsensitive) == 0 //
                || (!game.isEmpty() && service->exec().endsWith(game));
        });
        for (const KService::Ptr &service : services) {
            ids.append(service->desktopEntryName());
        }
    }
    ids.removeDuplicates();
    return ids;
}
