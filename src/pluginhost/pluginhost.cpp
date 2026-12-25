// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginhost.h"

#include "core/actionregistry.h"
#include "core/deckmanager.h"
#include "import/elgatoprofile.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>

#include <algorithm>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcPlugins, "kachel.plugins", QtInfoMsg)

namespace
{
constexpr QLatin1StringView PageRegisterEvent{"registerPropertyInspector"};

PluginProtocol::Device describe(const DeckDevice *device)
{
    return {device->id(), device->name(), device->columns(), device->rows()};
}

/** Without a state in the message, the request is meant for all states. */
int stateOf(const QJsonObject &payload)
{
    return payload["state"_L1].toInt(-1);
}

/** Plugins may address the key only, or only its copy in the editor; both look the same here. */
constexpr int SoftwareOnly = 2;
}

PluginHost::PluginHost(ActionRegistry *registry, const Paths &paths, QObject *parent)
    : QObject(parent)
    , m_registry(registry)
    , m_paths(paths)
    , m_restartDelays{1s, 3s, 10s, 30s, 60s}
{
    if (!m_server.listen()) {
        qCWarning(lcPlugins) << "Plugins cannot connect: no free port";
    }
    connect(&m_server, &PluginServer::received, this, &PluginHost::handleMessage);
    connect(&m_server, &PluginServer::registered, this, [this](const QString &id) {
        if (PluginBackend *plugin = m_pages.value(id)) {
            if (const auto event = find(plugin, id)) {
                plugin->send(PluginProtocol::plainEvent("propertyInspectorDidAppear"_L1, *event));
            }
            return;
        }
        for (PluginBackend *plugin : std::as_const(m_plugins)) {
            if (plugin->connection() == id) {
                plugin->handleRegistered();
            }
        }
    });
    connect(&m_server, &PluginServer::closed, this, [this](const QString &id) {
        for (PluginBackend *plugin : std::as_const(m_plugins)) {
            if (plugin->connection() == id) {
                plugin->handleClosed();
            }
        }
    });
}

PluginHost::~PluginHost()
{
    // All at once, so that a slow plugin does not hold up the others.
    for (PluginBackend *plugin : std::as_const(m_plugins)) {
        plugin->requestStop();
    }
    while (!m_plugins.isEmpty()) {
        unload(m_plugins.last());
    }
}

void PluginHost::load()
{
    const QDir dir(m_paths.plugins);
    const QStringList folders = dir.entryList({u"*.sdPlugin"_s}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &folder : folders) {
        add(dir.absoluteFilePath(folder));
    }
}

PluginBackend *PluginHost::add(const QString &folder)
{
    const QDir dir(folder);
    PluginManifest::Result result = PluginManifest::load(dir);
    if (!result) {
        qCWarning(lcPlugins).noquote() << "Skipping" << folder << "-" << result.detail;
        return nullptr;
    }
    if (plugin(result.manifest.uuid)) {
        qCWarning(lcPlugins).noquote() << "Skipping" << folder << "- another folder has the same plugin";
        return nullptr;
    }
    if (QFile translation(dir.filePath(PluginProtocol::language() + ".json"_L1)); translation.open(QIODevice::ReadOnly)) {
        result.manifest.translate(translation.readAll());
    }
    auto backend = std::make_unique<PluginBackend>(result.manifest, dir, this);
    PluginBackend *added = backend.get();
    connect(added, &PluginBackend::statusChanged, this, &PluginHost::pluginsChanged);
    m_plugins.append(added);
    m_registry->add(std::move(backend));
    if (m_started) {
        added->launch();
    }
    Q_EMIT pluginsChanged();
    return added;
}

void PluginHost::unload(PluginBackend *plugin)
{
    for (auto it = m_pages.begin(); it != m_pages.end();) {
        if (it.value() == plugin) {
            m_server.forget(it.key());
            it = m_pages.erase(it);
        } else {
            ++it;
        }
    }
    plugin->disconnect(this);
    m_plugins.removeOne(plugin);
    m_registry->remove(plugin->id());
}

void PluginHost::setDecks(DeckManager *decks)
{
    m_decks = decks;
    const auto existing = decks->decks();
    for (const DeckController *deck : existing) {
        m_devices.append(describe(deck->device()));
    }
    connect(decks, &DeckManager::deviceConnected, this, [this](const DeckDevice *device) {
        m_devices.append(describe(device));
        broadcast(PluginProtocol::deviceDidConnect(m_devices.last()));
    });
    connect(decks, &DeckManager::deviceDisconnected, this, [this](const QString &id) {
        m_devices.removeIf([&id](const PluginProtocol::Device &device) {
            return device.id == id;
        });
        broadcast(PluginProtocol::deviceDidDisconnect(id));
    });
    connect(decks, &DeckManager::wokeUp, this, [this] {
        broadcast({{u"event"_s, u"systemDidWakeUp"_s}});
    });
}

void PluginHost::start()
{
    m_started = true;
    for (PluginBackend *plugin : std::as_const(m_plugins)) {
        plugin->launch();
    }
}

void PluginHost::broadcast(const QJsonObject &message)
{
    for (PluginBackend *plugin : std::as_const(m_plugins)) {
        plugin->send(message);
    }
}

QList<PluginBackend *> PluginHost::plugins() const
{
    return m_plugins;
}

PluginBackend *PluginHost::plugin(const QString &uuid) const
{
    const auto it = std::ranges::find_if(m_plugins, [&uuid](const PluginBackend *plugin) {
        return plugin->manifest().uuid.compare(uuid, Qt::CaseInsensitive) == 0;
    });
    return it == m_plugins.end() ? nullptr : *it;
}

bool PluginHost::install(const PluginPackage &package, QString *error)
{
    const QDir dir(m_paths.plugins);
    PluginBackend *existing = plugin(package.manifest.uuid);
    const QString previous = existing ? existing->dir().absolutePath() : QString();
    if (existing) {
        unload(existing); // waits until its program has ended
    }
    const QString folder = PluginInstaller::install(package, dir, error);
    if (folder.isEmpty()) {
        if (!previous.isEmpty()) {
            add(previous);
        }
        return false;
    }
    if (!previous.isEmpty() && previous != folder) {
        QDir(previous).removeRecursively(); // was unpacked by hand under another name
    }
    return add(folder) != nullptr;
}

void PluginHost::remove(const QString &uuid)
{
    PluginBackend *existing = plugin(uuid);
    if (!existing) {
        return;
    }
    const QString id = existing->manifest().uuid;
    const QString log = existing->log().path();
    QDir dir = existing->dir();
    unload(existing);
    dir.removeRecursively();
    m_globalSettings.remove(id);
    QFile::remove(settingsFile(id));
    QFile::remove(log);
    QFile::remove(log + ".old"_L1);
    Q_EMIT pluginsChanged();
}

std::optional<PluginHost::SettingsPage> PluginHost::openPage(const QString &context)
{
    const auto event = m_decks ? m_decks->find(context) : std::nullopt;
    if (!event) {
        return std::nullopt;
    }
    for (PluginBackend *plugin : std::as_const(m_plugins)) {
        const ActionDefinition *action = plugin->manifest().action(event->action);
        if (!action || action->propertyInspector.isEmpty()) {
            continue;
        }
        closePage(context);
        m_pages.insert(context, plugin);
        // The page registers with the action's context, so both sides name the same thing.
        m_server.expect(context, PageRegisterEvent);
        const auto compact = [](const QJsonObject &json) {
            return QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
        };
        const QJsonObject info = PluginProtocol::info(plugin->manifest(), m_devices);
        const QJsonObject actionInfo = PluginProtocol::keyEvent("didReceiveSettings"_L1, *event, plugin->isMultiState(event->action));
        const QJsonArray arguments{QString::number(m_server.port()), context, PageRegisterEvent, compact(info), compact(actionInfo)};
        SettingsPage page;
        page.url = QUrl::fromLocalFile(plugin->dir().absoluteFilePath(action->propertyInspector));
        page.script = u"connectElgatoStreamDeckSocket(...%1)"_s.arg(QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact)));
        page.plugin = plugin->manifest().uuid;
        return page;
    }
    return std::nullopt;
}

void PluginHost::closePage(const QString &context)
{
    PluginBackend *plugin = m_pages.take(context);
    if (!plugin) {
        return;
    }
    const bool appeared = m_server.isRegistered(context);
    m_server.forget(context);
    if (const auto event = find(plugin, context); appeared && event) {
        plugin->send(PluginProtocol::plainEvent("propertyInspectorDidDisappear"_L1, *event));
    }
}

bool PluginHost::openDeepLink(const QUrl &url)
{
    const auto link = PluginProtocol::parseDeepLink(url);
    PluginBackend *target = link ? plugin(link->plugin) : nullptr;
    if (!target) {
        return false;
    }
    target->send({{u"event"_s, u"didReceiveDeepLink"_s}, {u"payload"_s, QJsonObject{{u"url"_s, link->url}}}});
    return true;
}

const PluginHost::Paths &PluginHost::paths() const
{
    return m_paths;
}

PluginServer &PluginHost::server()
{
    return m_server;
}

const QList<PluginProtocol::Device> &PluginHost::devices() const
{
    return m_devices;
}

QList<ActionEvent> PluginHost::visibleKeys(const PluginBackend &plugin) const
{
    QList<ActionEvent> events;
    const auto decks = m_decks ? m_decks->decks() : QList<DeckController *>();
    for (DeckController *deck : decks) {
        const auto visible = deck->visible();
        std::ranges::copy_if(visible, std::back_inserter(events), [&plugin](const ActionEvent &event) {
            return plugin.manifest().action(event.action) != nullptr;
        });
    }
    return events;
}

const QList<std::chrono::milliseconds> &PluginHost::restartDelays() const
{
    return m_restartDelays;
}

void PluginHost::setRestartDelays(const QList<std::chrono::milliseconds> &delays)
{
    m_restartDelays = delays;
}

std::optional<ActionEvent> PluginHost::find(const PluginBackend *plugin, const QString &context) const
{
    auto event = m_decks ? m_decks->find(context) : std::nullopt;
    return event && plugin->manifest().action(event->action) ? event : std::nullopt;
}

void PluginHost::handleMessage(const QString &sender, const QJsonObject &message)
{
    if (PluginBackend *plugin = m_pages.value(sender)) {
        // Pages put different things into "context", but can only mean their own key.
        if (handleShared(plugin, true, sender, message)) {
            return;
        }
        if (message["event"_L1].toString() == "sendToPlugin"_L1) {
            if (const auto event = find(plugin, sender)) {
                QJsonObject forward = PluginProtocol::plainEvent("sendToPlugin"_L1, *event);
                forward.insert(u"payload"_s, message["payload"_L1]);
                plugin->send(forward);
            }
            return;
        }
        qCDebug(lcPlugins) << "Ignoring" << message["event"_L1].toString() << "from a settings page of" << plugin->manifest().uuid;
        return;
    }
    const auto it = std::ranges::find(m_plugins, sender, &PluginBackend::connection);
    if (it == m_plugins.end()) {
        return;
    }
    const QString context = message["context"_L1].toString();
    if (!handleShared(*it, false, context, message)) {
        handlePlugin(*it, context, message);
    }
}

bool PluginHost::handleShared(PluginBackend *plugin, bool fromPage, const QString &context, const QJsonObject &message)
{
    const QString name = message["event"_L1].toString();
    const QJsonObject payload = message["payload"_L1].toObject();
    const QString requestId = message["id"_L1].toString();

    // Settings of one key. Whoever did not make a change is told about it.
    const auto reply = [&](QLatin1StringView eventName, bool toPage, const QString &id) {
        const auto event = find(plugin, context);
        if (!event) {
            return;
        }
        if (toPage) {
            sendToPage(*event, eventName, plugin, id);
        } else {
            plugin->sendKeyEvent(eventName, *event, id);
        }
    };
    if (name == "setSettings"_L1) {
        if (find(plugin, context)) {
            Q_EMIT plugin->settingsRequested(context, payload);
            reply("didReceiveSettings"_L1, !fromPage, {});
        }
    } else if (name == "getSettings"_L1) {
        reply("didReceiveSettings"_L1, fromPage, requestId);
    } else if (name == "setResources"_L1) {
        if (find(plugin, context)) {
            Q_EMIT plugin->resourcesRequested(context, payload);
            reply("didReceiveResources"_L1, !fromPage, {});
        }
    } else if (name == "getResources"_L1) {
        reply("didReceiveResources"_L1, fromPage, requestId);
    } else if (name == "setGlobalSettings"_L1) {
        setGlobalSettings(plugin, payload);
        const QJsonObject changed = PluginProtocol::didReceiveGlobalSettings(payload);
        if (fromPage) {
            plugin->send(changed);
        }
        for (auto it = m_pages.cbegin(); it != m_pages.cend(); ++it) {
            if (it.value() == plugin && !(fromPage && it.key() == context)) {
                m_server.send(it.key(), changed);
            }
        }
    } else if (name == "getGlobalSettings"_L1) {
        QJsonObject answer = PluginProtocol::didReceiveGlobalSettings(globalSettings(plugin->manifest().uuid));
        if (!requestId.isEmpty()) {
            answer.insert(u"id"_s, requestId);
        }
        if (fromPage) {
            m_server.send(context, answer);
        } else {
            plugin->send(answer);
        }
    } else if (name == "openUrl"_L1) {
        if (const QUrl url(payload["url"_L1].toString()); PluginProtocol::mayOpen(url)) {
            Q_EMIT openUrlRequested(url);
        } else {
            plugin->log().note(u"Did not open an address that is neither web nor mail: "_s + url.toString().left(200));
        }
    } else if (name == "logMessage"_L1) {
        plugin->log().note(payload["message"_L1].toString());
    } else {
        return false;
    }
    return true;
}

void PluginHost::handlePlugin(PluginBackend *plugin, const QString &context, const QJsonObject &message)
{
    const QString name = message["event"_L1].toString();
    const QJsonObject payload = message["payload"_L1].toObject();
    if (name == "switchToProfile"_L1) {
        switchProfile(plugin, message);
        return;
    }
    const auto event = find(plugin, context);
    if (!event) {
        return; // the key was removed in the meantime
    }
    if (name == "setTitle"_L1) {
        if (payload["target"_L1].toInt() != SoftwareOnly) {
            Q_EMIT plugin->titleRequested(context, payload["title"_L1].toString(), stateOf(payload));
        }
    } else if (name == "setImage"_L1) {
        if (payload["target"_L1].toInt() != SoftwareOnly) {
            Q_EMIT plugin->imageRequested(context, payload["image"_L1].toString(), stateOf(payload));
        }
    } else if (name == "setState"_L1) {
        Q_EMIT plugin->stateRequested(context, stateOf(payload));
    } else if (name == "showOk"_L1 || name == "showAlert"_L1) {
        Q_EMIT plugin->feedbackRequested(context, name == "showOk"_L1);
    } else if (name == "sendToPropertyInspector"_L1) {
        QJsonObject forward = PluginProtocol::plainEvent("sendToPropertyInspector"_L1, *event);
        forward.insert(u"payload"_s, message["payload"_L1]);
        m_server.send(context, forward);
    } else {
        qCDebug(lcPlugins) << "Ignoring" << name << "from" << plugin->manifest().uuid;
    }
}

void PluginHost::sendToPage(const ActionEvent &event, QLatin1StringView name, const PluginBackend *plugin, const QString &requestId)
{
    if (m_pages.value(event.context) != plugin) {
        return;
    }
    QJsonObject message = PluginProtocol::keyEvent(name, event, plugin->isMultiState(event.action));
    if (!requestId.isEmpty()) {
        message.insert(u"id"_s, requestId);
    }
    m_server.send(event.context, message);
}

void PluginHost::switchProfile(PluginBackend *plugin, const QJsonObject &message)
{
    const QString device = message["device"_L1].toString();
    const QString wanted = message["payload"_L1].toObject()["profile"_L1].toString();
    DeckController *deck = m_decks ? m_decks->deck(device) : nullptr;
    if (!deck) {
        return;
    }
    const QString current = deck->profile().id;
    if (wanted.isEmpty()) {
        // Without a name, the plugin wants to go back to where it came from.
        deck->switchProfile(m_previousProfiles.take(device));
        return;
    }
    const QString target = profileFor(plugin, deck, wanted);
    if (target.isEmpty()) {
        plugin->log().note(u"There is no profile named “%1” to switch to."_s.arg(wanted));
        return;
    }
    if (target != current) {
        deck->switchProfile(target);
        m_previousProfiles.insert(device, current);
    }
    if (const QJsonValue page = message["payload"_L1]["page"_L1]; page.isDouble()) {
        deck->goToPage(deck->profile().pageOrder().value(page.toInt()));
    }
}

QString PluginHost::profileFor(PluginBackend *plugin, DeckController *deck, const QString &name) const
{
    if (const QString file = plugin->manifest().profiles.value(name); !file.isEmpty()) {
        const QSize size(deck->device()->columns(), deck->device()->rows());
        const ElgatoProfile bundled = ElgatoProfile::read(plugin->dir().filePath(file), size, *m_registry, *m_decks->store());
        if (bundled.error == ElgatoProfile::Error::None) {
            // The ID in the file stays the same, so this is only added once.
            const Profile &profile = bundled.profiles.first();
            deck->addProfile(profile);
            return profile.id;
        }
        plugin->log().note(u"The profile “%1” cannot be read: %2"_s.arg(name, bundled.detail));
    }
    const auto it = std::ranges::find(deck->profiles(), name.section(u'/', -1), &Profile::name);
    return it == deck->profiles().end() ? QString() : it->id;
}

QString PluginHost::settingsFile(const QString &uuid) const
{
    return QDir(m_paths.settings).filePath(uuid + ".json"_L1);
}

QJsonObject PluginHost::globalSettings(const QString &uuid)
{
    auto it = m_globalSettings.find(uuid);
    if (it == m_globalSettings.end()) {
        QFile file(settingsFile(uuid));
        it = m_globalSettings.insert(uuid, file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject());
    }
    return *it;
}

void PluginHost::setGlobalSettings(PluginBackend *plugin, const QJsonObject &settings)
{
    const QString uuid = plugin->manifest().uuid;
    if (globalSettings(uuid) == settings) {
        return;
    }
    m_globalSettings.insert(uuid, settings);
    QDir().mkpath(m_paths.settings);
    QSaveFile file(settingsFile(uuid));
    if (file.open(QIODevice::WriteOnly)) {
        // Plugins keep passwords and access tokens here.
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        file.write(QJsonDocument(settings).toJson());
    }
    if (!file.commit()) {
        plugin->log().note(u"The settings of the plugin cannot be saved: "_s + file.errorString());
    }
}
