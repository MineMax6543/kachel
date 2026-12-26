// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginhost/pluginbackend.h"
#include "pluginhost/plugininstaller.h"
#include "pluginhost/pluginprotocol.h"

#include <QHash>
#include <QPointer>
#include <QSocketNotifier>

#include <chrono>

class ActionRegistry;
class DeckController;
class DeckManager;

/**
 * Connects the installed plugins to the actions and decks. The core runs their programs and
 * talks to them and their settings pages.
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
    /** What a profile for another app has to say about them. */
    rust::Vec<core::PluginInfo> installed() const;
    bool install(const PluginPackage &package, QString *error = nullptr);
    /** Deletes the plugin and its settings. Its keys stay, but show that something is missing. */
    void remove(const QString &uuid);
    void restart(const PluginBackend &plugin);

    std::optional<SettingsPage> openPage(const QString &context);
    void closePage(const QString &context);

    /** Passes a streamdeck:// address to the plugin it names. Returns false if there is none. */
    bool openDeepLink(const QUrl &url);

    void setRestartDelays(const QList<std::chrono::milliseconds> &delays);
    /** For PluginBackend */
    core::Host &core();

Q_SIGNALS:
    void pluginsChanged();
    void openUrlRequested(const QUrl &url);

private:
    PluginBackend *add(const QString &folder);
    /** Takes the actions of the plugin away and deletes @p plugin. The core still knows it. */
    void detach(PluginBackend *plugin);
    /** Tells the core about the language and colors, which plugins get to know when they start. */
    void describeDesktop();
    /** Works through what plugins and pages have sent. */
    void receive();
    /** Carries out what the core asks for after a call to it. */
    void run();
    void carryOut(const core::HostEffect &effect);
    /** Describes the key with this context, if there is one. */
    core::Event find(const rust::String &context) const;
    void switchProfile(PluginBackend *plugin, const core::HostEffect &effect);
    /** The profile that a plugin calls @p name. Fetches it from the plugin if necessary. */
    QString profileFor(PluginBackend *plugin, DeckController *deck, const QString &name);

    ActionRegistry *const m_registry;
    const QString m_directory;
    rust::Box<core::Host> m_core;
    QSocketNotifier m_news;
    QPointer<DeckManager> m_decks;
    QList<PluginBackend *> m_plugins; ///< owned by the registry
    QHash<QString, QString> m_previousProfiles; ///< device to profile, for plugins that switch back
    bool m_started = false;
};
