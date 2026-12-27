// SPDX-License-Identifier: GPL-3.0-or-later
// An app is a folder with an identifier inside, which stays the same when the app is moved.
#include "portable/systemapps.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFileIconProvider>
#include <QHash>
#include <QProcess>
#include <QUrl>

#include <CoreFoundation/CoreFoundation.h>

using namespace Qt::StringLiterals;

namespace
{
struct App {
    QString name;
    QString path;
};

QString nameOf(CFURLRef url, const QString &path)
{
    QString name;
    CFStringRef text = nullptr;
    if (CFURLCopyResourcePropertyForKey(url, kCFURLLocalizedNameKey, &text, nullptr) && text) {
        name = QString::fromCFString(text);
        CFRelease(text);
    }
    name = name.isEmpty() ? QFileInfo(path).fileName() : name;
    return name.endsWith(".app"_L1) ? name.chopped(4) : name;
}

void add(QHash<QString, App> &apps, const QString &path)
{
    const CFURLRef url = QUrl::fromLocalFile(path).toCFURL();
    if (const CFBundleRef bundle = CFBundleCreate(nullptr, url)) {
        const QString id = QString::fromCFString(CFBundleGetIdentifier(bundle));
        if (!id.isEmpty() && !apps.contains(id)) {
            apps.insert(id, {nameOf(url, path), path});
        }
        CFRelease(bundle);
    }
    CFRelease(url);
}

const QHash<QString, App> &apps()
{
    static QHash<QString, App> found;
    static QDeadlineTimer fresh;
    if (!fresh.hasExpired()) {
        return found;
    }
    found.clear();
    const QString folders[] = {u"/Applications"_s, QDir::homePath() + "/Applications"_L1, u"/System/Applications"_s, u"/System/Cryptexes/App/System/Applications"_s};
    for (const QString &folder : folders) {
        const auto entries = QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : entries) {
            if (entry.fileName().endsWith(".app"_L1)) {
                add(found, entry.filePath());
                continue;
            }
            // Some come in a folder of their own.
            const auto inside = QDir(entry.filePath()).entryInfoList({u"*.app"_s}, QDir::Dirs);
            for (const QFileInfo &app : inside) {
                add(found, app.filePath());
            }
        }
    }
    add(found, u"/System/Library/CoreServices/Finder.app"_s);
    fresh.setRemainingTime(60'000);
    return found;
}
}

QList<InstalledApps::Info> SystemApps::all()
{
    QList<InstalledApps::Info> list;
    for (const auto &[id, app] : apps().asKeyValueRange()) {
        list.append({id, app.name, {}});
    }
    return list;
}

QString SystemApps::icon(const QString &id)
{
    const QString path = apps().value(id).path;
    return path.isEmpty() ? QString() : InstalledApps::keepIcon(id, QFileIconProvider().icon(QFileInfo(path)).pixmap(QSize(128, 128), 1.0).toImage());
}

bool SystemApps::start(const QString &id)
{
    const QString path = apps().value(id).path;
    return !path.isEmpty() && QProcess::startDetached(u"/usr/bin/open"_s, {path});
}
