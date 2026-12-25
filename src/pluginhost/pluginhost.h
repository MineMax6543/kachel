// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginhost/pluginbackend.h"
#include "pluginhost/plugininstaller.h"
#include "pluginhost/pluginprotocol.h"
#include "pluginhost/pluginserver.h"

#include <QPointer>

#include <chrono>

class ActionRegistry;
class DeckController;
class DeckManager;

/**
 * Runs the installed plugins and carries messages between them, their settings pages and the
 * decks. A plugin or page can only read and change keys that show one of the plugin's actions.
 */
class PluginHost : public QObject
{
    Q_OBJECT
public:
    struct Paths {
        QString plugins;
        QString settings; ///< settings that plugins share between their keys
        QString logs;
        QString webHost; ///< the program that runs HTML plugins
    };
    /** What a browser view needs to show the settings page of a key. */
    struct SettingsPage {
        QUrl url;
        QString script; ///< to be run once the page is loaded
        QString plugin;
    };

    PluginHost(ActionRegistry *registry, const Paths &paths, QObject *parent = nullptr);
    ~PluginHost() override;

    /** Registers the actions of all installed plugins, but does not start any program yet. */
    void load();
    void setDecks(DeckManager *decks);
    /** Starts the plugins and keeps them running from now on. */
    void start();

    QList<PluginBackend *> plugins() const;
    PluginBackend *plugin(const QString &uuid) const;
    bool install(const PluginPackage &package, QString *error = nullptr);
    /** Deletes the plugin and its settings. Its keys stay, but show that something is missing. */
    void remove(const QString &uuid);

    std::optional<SettingsPage> openPage(const QString &context);
    void closePage(const QString &context);

    /** Passes a streamdeck:// address to the plugin it names. Returns false if there is none. */
    bool openDeepLink(const QUrl &url);

    // For PluginBackend
    const Paths &paths() const;
    PluginServer &server();
    const QList<PluginProtocol::Device> &devices() const;
    QList<ActionEvent> visibleKeys(const PluginBackend &plugin) const;
    const QList<std::chrono::milliseconds> &restartDelays() const;
    void setRestartDelays(const QList<std::chrono::milliseconds> &delays);

Q_SIGNALS:
    void pluginsChanged();
    void openUrlRequested(const QUrl &url);

private:
    PluginBackend *add(const QString &folder);
    void unload(PluginBackend *plugin);
    void broadcast(const QJsonObject &message);
    void handleMessage(const QString &sender, const QJsonObject &message);
    /** Requests that plugins and pages have in common. Returns false if it is none of them. */
    bool handleShared(PluginBackend *plugin, bool fromPage, const QString &context, const QJsonObject &message);
    void handlePlugin(PluginBackend *plugin, const QString &context, const QJsonObject &message);
    std::optional<ActionEvent> find(const PluginBackend *plugin, const QString &context) const;
    void sendToPage(const ActionEvent &event, QLatin1StringView name, const PluginBackend *plugin, const QString &requestId = {});
    void switchProfile(PluginBackend *plugin, const QJsonObject &message);
    /** The profile that a plugin calls @p name. Fetches it from the plugin if necessary. */
    QString profileFor(PluginBackend *plugin, DeckController *deck, const QString &name) const;

    QString settingsFile(const QString &uuid) const;
    QJsonObject globalSettings(const QString &uuid);
    void setGlobalSettings(PluginBackend *plugin, const QJsonObject &settings);

    ActionRegistry *const m_registry;
    const Paths m_paths;
    PluginServer m_server;
    QPointer<DeckManager> m_decks;
    QList<PluginProtocol::Device> m_devices;
    QList<PluginBackend *> m_plugins; ///< owned by the registry
    QHash<QString, PluginBackend *> m_pages; ///< open settings pages by context
    QHash<QString, QJsonObject> m_globalSettings;
    QHash<QString, QString> m_previousProfiles; ///< device to profile, for plugins that switch back
    QList<std::chrono::milliseconds> m_restartDelays;
    bool m_started = false;
};
