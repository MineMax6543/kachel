// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/installedapps.h"

/** The installed apps, as Windows and macOS know them. */
namespace SystemApps
{
/** Not sorted, and without icons: getting one takes a while. */
QList<InstalledApps::Info> all();
/** A picture file. Empty if there is none. */
QString icon(const QString &id);
bool start(const QString &id);
#ifdef Q_OS_WIN
/** The ID of the app that a process belongs to. The name of its program if it is no installed one. */
QString ofProcess(unsigned long process);
#endif
}
