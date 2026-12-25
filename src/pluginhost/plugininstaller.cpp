// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/plugininstaller.h"

using Bridge::text;

QString PluginInstaller::nodeVersion()
{
    return text(core::node_version());
}

PluginPackage PluginInstaller::inspect(const QString &file)
{
    const core::Package found = core::inspect_package(text(file));
    PluginPackage package;
    package.file = file;
    package.folder = text(found.folder);
    package.manifest = PluginManifest::fromCore(found.manifest);
    package.error = PluginPackage::Error(found.error);
    package.detail = text(found.detail);
    package.foreignParts = found.foreign_parts;
    return package;
}

QString PluginInstaller::install(const PluginPackage &package, const QDir &pluginsDir, QString *error)
{
    try {
        return text(core::install_package(text(package.file), text(package.manifest.uuid), text(pluginsDir.absolutePath())));
    } catch (const rust::Error &problem) {
        if (error) {
            *error = QString::fromUtf8(problem.what());
        }
        return {};
    }
}
