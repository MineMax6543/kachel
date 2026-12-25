// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/plugininstaller.h"

#include "import/ziparchive.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTemporaryDir>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 MaxTotalSize = 2LL * 1024 * 1024 * 1024;
constexpr qint64 MaxManifestSize = 16 * 1024 * 1024;

PluginPackage::Error readFiles(const QString &file, QString *detail, const ZipArchive::Visit &visit)
{
    switch (ZipArchive::read(file, MaxTotalSize, detail, visit)) {
    case ZipArchive::Result::Done:
        return PluginPackage::Error::None;
    case ZipArchive::Result::Unsafe:
        return PluginPackage::Error::Unsafe;
    case ZipArchive::Result::Stopped:
    case ZipArchive::Result::Unreadable:
        break;
    }
    return PluginPackage::Error::Unreadable;
}

bool hasSuffix(const QString &name, std::initializer_list<QLatin1StringView> suffixes)
{
    return std::ranges::any_of(suffixes, [&name](QLatin1StringView suffix) {
        return name.endsWith(suffix, Qt::CaseInsensitive);
    });
}

bool isPluginFolder(const QString &name)
{
    return name.endsWith(".sdPlugin"_L1, Qt::CaseInsensitive);
}
}

QString PluginInstaller::folderName(const QString &uuid)
{
    return uuid + ".sdPlugin"_L1;
}

PluginPackage PluginInstaller::inspect(const QString &file)
{
    PluginPackage package;
    package.file = file;

    QStringList folders;
    QHash<QString, QByteArray> beginnings; // of every file, by its path inside the plugin
    QByteArray manifest;
    bool foreign = false;
    bool native = false;
    const PluginPackage::Error error = readFiles(file, &package.detail, [&](const ZipArchive::Entry &entry, const ZipArchive::Read &read) {
        const QString &folder = entry.path.first();
        if (entry.path.size() < 2 || !isPluginFolder(folder)) {
            return true;
        }
        if (!folders.contains(folder)) {
            folders.append(folder);
        }
        const QString path = entry.path.sliced(1).join(u'/');
        QByteArray beginning = read(8);
        if (path == "manifest.json"_L1) {
            manifest = beginning;
            while (manifest.size() < MaxManifestSize) {
                const QByteArray more = read(64 * 1024);
                if (more.isEmpty()) {
                    break;
                }
                manifest += more;
            }
        }
        if (hasSuffix(path, {".exe"_L1, ".dll"_L1, ".dylib"_L1, ".node"_L1})) {
            (beginning.startsWith("\x7f" "ELF") ? native : foreign) = true;
        } else if (hasSuffix(path, {".so"_L1})) {
            native = true;
        }
        beginnings.insert(path, beginning);
        return true;
    });
    if (error != PluginPackage::Error::None) {
        package.error = error;
        return package;
    }
    if (folders.size() != 1) {
        package.detail = u"There must be exactly one folder ending in .sdPlugin"_s;
        return package;
    }
    package.folder = folders.first();
    package.foreignParts = foreign && !native;

    const PluginManifest::Result result = PluginManifest::parse(manifest, package.folder.chopped(9));
    package.manifest = result.manifest;
    package.detail = result.detail;
    switch (result.error) {
    case PluginManifest::Error::None:
        break;
    case PluginManifest::Error::Encrypted:
        package.error = PluginPackage::Error::Encrypted;
        return package;
    case PluginManifest::Error::WindowsOnly:
        package.error = PluginPackage::Error::WindowsOnly;
        return package;
    case PluginManifest::Error::Missing:
    case PluginManifest::Error::Invalid:
        return package;
    }
    const QByteArray code = beginnings.value(package.manifest.codePath);
    if (code.isEmpty()) {
        package.detail = u"The program is missing: "_s + package.manifest.codePath;
        return package;
    }
    if (code.startsWith("ELGATO")) {
        package.error = PluginPackage::Error::Encrypted;
        package.detail = u"The program is encrypted"_s;
        return package;
    }
    package.error = PluginPackage::Error::None;
    return package;
}

QString PluginInstaller::install(const PluginPackage &package, const QDir &pluginsDir, QString *error)
{
    const auto fail = [error](const QString &reason) {
        if (error) {
            *error = reason;
        }
        return QString();
    };
    // Checked again, because the file may have changed since the user was asked.
    const PluginPackage current = inspect(package.file);
    if (current.error != PluginPackage::Error::None || current.manifest.uuid != package.manifest.uuid) {
        return fail(u"The file has changed: "_s + current.detail);
    }
    if (!pluginsDir.mkpath(u"."_s)) {
        return fail(u"The plugin folder cannot be created"_s);
    }
    // Next to the target, so that moving it into place is a single step.
    const QTemporaryDir staging(pluginsDir.filePath(u".installing-XXXXXX"_s));
    if (!staging.isValid()) {
        return fail(staging.errorString());
    }
    const QDir stagingDir(staging.path());
    const QString fresh = stagingDir.filePath(u"new"_s);
    const QString old = stagingDir.filePath(u"old"_s);
    QString detail;
    const PluginPackage::Error unpacked = readFiles(package.file, &detail, [&](const ZipArchive::Entry &entry, const ZipArchive::Read &read) {
        if (entry.path.size() < 2 || entry.path.first() != current.folder) {
            return true;
        }
        const QString path = fresh + u'/' + entry.path.sliced(1).join(u'/');
        QFile out(path);
        if (!QDir().mkpath(QFileInfo(path).path()) || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            detail = u"Cannot write "_s + path;
            return false;
        }
        for (QByteArray data = read(256 * 1024); !data.isEmpty(); data = read(256 * 1024)) {
            if (out.write(data) != data.size()) {
                detail = out.errorString();
                return false;
            }
        }
        if (entry.executable) {
            out.setPermissions(out.permissions() | QFileDevice::ExeOwner);
        }
        return out.flush();
    });
    if (unpacked != PluginPackage::Error::None) {
        return fail(u"Unpacking failed: "_s + detail);
    }
    const QString target = pluginsDir.absoluteFilePath(folderName(current.manifest.uuid));
    const bool replaces = QFileInfo::exists(target);
    if (replaces && !QDir().rename(target, old)) {
        return fail(u"The old version cannot be moved away"_s);
    }
    if (!QDir().rename(fresh, target)) {
        if (replaces) {
            QDir().rename(old, target);
        }
        return fail(u"The new version cannot be moved into place"_s);
    }
    return target;
}
