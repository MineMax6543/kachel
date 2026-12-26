// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/pluginpanel.h"

#include "core/imageloader.h"
#include "pluginhost/pluginhost.h"

#include <KLocalizedString>

#include <QDesktopServices>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcInstall, "kachel.install", QtInfoMsg)

namespace
{
QString statusText(PluginBackend::Status status)
{
    switch (status) {
    case PluginBackend::Status::Stopped:
        return i18nc("@info:status of a plugin", "Stopped");
    case PluginBackend::Status::Starting:
        return i18nc("@info:status of a plugin", "Starting…");
    case PluginBackend::Status::Running:
        return i18nc("@info:status of a plugin", "Running");
    case PluginBackend::Status::Waiting:
        return i18nc("@info:status of a plugin", "Crashed, starting again…");
    case PluginBackend::Status::Failed:
        break;
    }
    return i18nc("@info:status of a plugin", "Not running");
}

/** Remarks on what may not work, for the user to read before installing. */
QStringList notes(const PluginPackage &package)
{
    QStringList notes;
    if (package.foreignParts) {
        notes << i18n("Parts of this plugin are made for Windows or macOS only. Some of its features may not work.");
    }
    const QString wanted = package.manifest.nodeVersion.section(u'.', 0, 0);
    if (package.manifest.kind == PluginManifest::Kind::Node && !wanted.isEmpty()) {
        const QString present = PluginInstaller::nodeVersion().section(u'.', 0, 0);
        if (present.isEmpty()) {
            notes << i18n("This plugin needs Node.js, which is not installed. Install the package “nodejs” first.");
        } else if (present != wanted) {
            notes << i18n("Made for Node.js %1. This computer has version %2, which usually works too.", wanted, present);
        }
    }
    return notes;
}
}

PluginPanel::PluginPanel(PluginHost *host, QObject *parent)
    : QObject(parent)
    , m_host(host)
{
    connect(host, &PluginHost::pluginsChanged, this, &PluginPanel::installedChanged);
    connect(host, &PluginHost::openUrlRequested, this, &PluginPanel::openExternally);
}

QVariantList PluginPanel::installed() const
{
    QVariantList list;
    const auto plugins = m_host->plugins();
    for (const PluginBackend *plugin : plugins) {
        const PluginManifest &manifest = plugin->manifest();
        list.append(QVariantMap{
            {u"uuid"_s, manifest.uuid},
            {u"name"_s, manifest.name},
            {u"version"_s, manifest.version},
            {u"author"_s, manifest.author},
            {u"description"_s, manifest.description},
            {u"image"_s, ImageLoader::load(plugin->resolveImage(manifest.icon), 96)},
            {u"statusText"_s, statusText(plugin->status())},
            {u"failed"_s, plugin->status() == PluginBackend::Status::Failed},
            {u"problem"_s, plugin->problem()},
        });
    }
    return list;
}

QVariantMap PluginPanel::candidate() const
{
    return m_candidate;
}

QVariantMap PluginPanel::failure() const
{
    return m_failure;
}

bool PluginPanel::isPluginFile(const QUrl &file)
{
    return file.isLocalFile() && (file.path().endsWith(".kachelPlugin"_L1, Qt::CaseInsensitive) || file.path().endsWith(".streamDeckPlugin"_L1, Qt::CaseInsensitive));
}

void PluginPanel::fail(const QString &title, const QString &text)
{
    m_failure = {{u"title"_s, title}, {u"text"_s, text}};
    Q_EMIT failureChanged();
}

void PluginPanel::open(const QUrl &file)
{
    dismiss();
    m_package = PluginInstaller::inspect(file.toLocalFile());
    if (m_package.error != PluginPackage::Error::None) {
        qCWarning(lcInstall).noquote() << "Cannot install" << file.toLocalFile() << "-" << m_package.detail;
    }
    switch (m_package.error) {
    case PluginPackage::Error::None:
        break;
    case PluginPackage::Error::Encrypted:
        fail(i18nc("@title:window", "Encrypted Plugin"),
             i18n("Elgato encrypts many plugins in its Marketplace so that only its own app can run them. "
                  "Check whether the developer also offers this plugin elsewhere, for example on GitHub."));
        return;
    case PluginPackage::Error::WindowsOnly:
        fail(i18nc("@title:window", "Not Made for Linux"), i18n("This plugin only contains a program for Windows or macOS. Running Windows plugins with Wine is planned for a later version."));
        return;
    case PluginPackage::Error::Unsafe:
        fail(i18nc("@title:window", "Unsafe Plugin File"), i18n("This file was not installed because it could write outside of its own folder or is far too large."));
        return;
    case PluginPackage::Error::WrongSuffix:
        fail(i18nc("@title:window", "Wrong File Type"),
             i18n("This plugin contains deck apps, which only work in Kachel. Such plugins must come as a .kachelPlugin file. Ask the developer for that file."));
        return;
    case PluginPackage::Error::Unreadable:
        fail(i18nc("@title:window", "Not a Plugin"), i18n("This file is not a plugin, or it is damaged."));
        return;
    }
    const PluginManifest &manifest = m_package.manifest;
    m_candidate = {
        {u"name"_s, manifest.name},
        {u"version"_s, manifest.version},
        {u"author"_s, manifest.author},
        {u"description"_s, manifest.description},
        {u"update"_s, m_host->plugin(manifest.uuid) != nullptr},
        {u"notes"_s, notes(m_package)},
    };
    Q_EMIT candidateChanged();
}

void PluginPanel::installCandidate()
{
    const PluginPackage package = m_package;
    dismiss();
    QString error;
    if (!m_host->install(package, &error)) {
        qCWarning(lcInstall).noquote() << "Installing failed:" << error;
        fail(i18nc("@title:window", "Installing Failed"), i18n("The plugin could not be installed. Check that there is enough free space and try again."));
    }
}

void PluginPanel::dismiss()
{
    m_package = {};
    if (!m_candidate.isEmpty()) {
        m_candidate.clear();
        Q_EMIT candidateChanged();
    }
    if (!m_failure.isEmpty()) {
        m_failure.clear();
        Q_EMIT failureChanged();
    }
}

void PluginPanel::remove(const QString &uuid)
{
    m_host->remove(uuid);
}

void PluginPanel::restart(const QString &uuid)
{
    if (PluginBackend *plugin = m_host->plugin(uuid)) {
        plugin->restart();
    }
}

void PluginPanel::showLog(const QString &uuid)
{
    if (PluginBackend *plugin = m_host->plugin(uuid)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(plugin->log().path()));
    }
}

QVariantMap PluginPanel::openPage(const QString &context)
{
    const auto page = m_host->openPage(context);
    if (!page) {
        return {};
    }
    return {{u"url"_s, page->url}, {u"script"_s, page->script}, {u"plugin"_s, page->plugin}};
}

void PluginPanel::closePage(const QString &context)
{
    m_host->closePage(context);
}

void PluginPanel::openExternally(const QUrl &url)
{
    if (PluginProtocol::mayOpen(url)) {
        QDesktopServices::openUrl(url);
    }
}
