// SPDX-License-Identifier: GPL-3.0-or-later
// For trying the portable build on Linux, which knows no apps.
#include "portable/systemapps.h"

QList<InstalledApps::Info> SystemApps::all()
{
    return {};
}

QString SystemApps::icon(const QString &)
{
    return {};
}

bool SystemApps::start(const QString &)
{
    return false;
}
