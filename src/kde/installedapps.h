// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#ifdef KACHEL_LINUX_DESKTOP
#include <KService>
#endif

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

/** The apps in the start menu, and the games installed with Steam. */
namespace InstalledApps
{
struct Info {
    /**
     * The name of the desktop file without its ending, or what Windows or macOS calls the app.
     * Games are steam_app_<number> everywhere.
     */
    QString id;
    QString name;
    QString icon; ///< its name, or a picture file
};

/** Reads the installed games from Steam's library folders. @p steam is the main folder of Steam. */
QList<Info> steamGames(const QString &steam);
#ifdef KACHEL_LINUX_DESKTOP
/** What belongs to a desktop file, given without its ending. Null if there is none. */
KService::Ptr service(const QString &id);
#else
/** Saves the picture of an app for this start of Kachel and returns the file. */
QString keepIcon(const QString &id, const QImage &image);
bool start(const QString &id);
#endif
/** Whether apps can be listed and started here. */
bool isSupported();
/** Sorted by name. The icon may be missing, as getting all of them can take a while. */
QList<Info> all();
/** What is known about an app. Apps that are not installed keep their ID as name. */
Info find(const QString &id);
/** The icon, also where all() left it out. */
QString icon(const Info &app);
/** The IDs under which a window's app may be known, most specific first. */
QStringList idsForWindow(const QString &appId, const QString &windowClass);
}
