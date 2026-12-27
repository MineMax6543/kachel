// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <KService>

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

/** The apps in the start menu, and the games installed with Steam. */
namespace InstalledApps
{
struct Info {
    QString id; ///< name of the desktop file without its ending, or steam_app_<number>
    QString name;
    QString icon;
};

/** Reads the installed games from Steam's library folders. @p steam is the main folder of Steam. */
QList<Info> steamGames(const QString &steam);
/** What belongs to a desktop file, given without its ending. Null if there is none. */
KService::Ptr service(const QString &id);
/** Sorted by name. */
QList<Info> all();
/** What is known about an app. Apps that are not installed keep their ID as name. */
Info find(const QString &id);
/** The IDs under which a window's app may be known, most specific first. */
QStringList idsForWindow(const QString &appId, const QString &windowClass);
}
