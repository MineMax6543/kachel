// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginhost/pluginmanifest.h"

#include <QObject>

/** A *.kachelPlugin or *.streamDeckPlugin file and whether it can be installed. */
class PluginPackage
{
    Q_GADGET
public:
    enum class Error {
        None,
        Unreadable, ///< not a plugin file, or damaged
        Encrypted, ///< only Elgato's app can run it
        WindowsOnly,
        Unsafe, ///< tries to write outside of its folder, or is absurdly large
        WrongSuffix, ///< has deck apps, but is not a *.kachelPlugin file
    };
    Q_ENUM(Error)

    QString file;
    QString folder; ///< the *.sdPlugin folder inside the file
    PluginManifest manifest;
    Error error = Error::Unreadable;
    QString detail; ///< technical detail for the log
    /** Brings programs or libraries for Windows or macOS but none for Linux. */
    bool foreignParts = false;
};

namespace PluginInstaller
{
/** Version of the installed Node.js, or an empty string. */
QString nodeVersion();
/** Looks into @p file without writing anything. */
PluginPackage inspect(const QString &file);
/**
 * Unpacks @p package below @p pluginsDir and replaces an older version. The old version stays
 * in place until the new one is complete. Returns the folder, or an empty string on failure.
 */
QString install(const PluginPackage &package, const QDir &pluginsDir, QString *error = nullptr);
}
