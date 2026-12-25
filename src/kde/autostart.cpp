// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/autostart.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KShell>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
/** The name that Plasma's own settings use for the app too. */
QString file()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/autostart/org.kachel.kachel.desktop"_L1;
}
}

bool Autostart::isEnabled()
{
    return QFile::exists(file()) && !KDesktopFile(file()).desktopGroup().readEntry("Hidden", false);
}

bool Autostart::setEnabled(bool enabled)
{
    const QString path = file();
    if (!enabled) {
        return !QFile::exists(path) || QFile::remove(path);
    }
    QDir().mkpath(QFileInfo(path).path());
    KDesktopFile entry(path);
    KConfigGroup group = entry.desktopGroup();
    group.writeEntry("Type", u"Application"_s);
    group.writeEntry("Name", u"Kachel"_s);
    group.writeEntry("Icon", u"kachel"_s);
    group.writeEntry("Exec", KShell::joinArgs({QCoreApplication::applicationFilePath(), u"--background"_s}));
    group.deleteEntry("Hidden");
    return entry.syncNow();
}
