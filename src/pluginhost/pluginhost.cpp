// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginhost.h"

#include "core/actionregistry.h"
#include "core/convert.h"
#include "core/deckmanager.h"
#include "import/elgatoprofile.h"

#include <QGuiApplication>
#include <QPalette>

#include <algorithm>

using namespace Qt::StringLiterals;
using Bridge::text;

namespace
{
/** So many messages are handled at once before the window gets its turn again. */
constexpr int BatchSize = 100;

core::Device describe(const DeckDevice *device)
{
    return {text(device->id()), text(device->name()), device->columns(), device->rows(), device->dials(), device->model().kind, device->model().part};
}
}

PluginHost::PluginHost(ActionRegistry *registry, const Paths &paths, QObject *parent)
    : QObject(parent)
    , m_registry(registry)
    , m_directory(paths.plugins)
    , m_core(core::new_host({text(paths.plugins), text(paths.settings), text(paths.logs), text(paths.webHost)}))
    , m_news(m_core->descriptor(), QSocketNotifier::Read)
{
    describeDesktop();
    connect(&m_news, &QSocketNotifier::activated, this, &PluginHost::receive);
}

PluginHost::~PluginHost()
{
    // All at once, so that a slow plugin does not hold up the others.
    for (const PluginBackend *plugin : std::as_const(m_plugins)) {
        m_core->request_stop(text(plugin->manifest().uuid));
    }
    while (!m_plugins.isEmpty()) {
        const rust::String uuid = text(m_plugins.last()->manifest().uuid);
        detach(m_plugins.last());
        m_core->unload(uuid);
    }
}

core::Host &PluginHost::core()
{
    return *m_core;
}

void PluginHost::describeDesktop()
{
    const QColor accent = QGuiApplication::palette().color(QPalette::Highlight);
    core::host_set_desktop(*m_core, text(PluginProtocol::language()), text(accent.name()));
}

void PluginHost::load()
{
    const auto folders = m_core->folders();
    for (const rust::String &folder : folders) {
        add(text(folder));
    }
}

PluginBackend *PluginHost::add(const QString &folder)
{
    const rust::String uuid = m_core->add(text(folder));
    if (uuid.empty()) {
        return nullptr;
    }
    auto backend = std::make_unique<PluginBackend>(PluginManifest::fromCore(m_core->manifest(uuid)), QDir(folder), this);
    PluginBackend *added = backend.get();
    connect(added, &PluginBackend::statusChanged, this, &PluginHost::pluginsChanged);
    m_plugins.append(added);
    m_registry->add(std::move(backend));
    if (m_started) {
        describeDesktop();
        m_core->launch(uuid);
        run();
    }
    Q_EMIT pluginsChanged();
    return added;
}

void PluginHost::detach(PluginBackend *plugin)
{
    m_core->close_pages(text(plugin->manifest().uuid));
    m_plugins.removeOne(plugin);
    m_registry->remove(plugin->id());
}

void PluginHost::setDecks(DeckManager *decks)
{
    m_decks = decks;
    const auto existing = decks->decks();
    for (const DeckController *deck : existing) {
        m_core->device_connected(describe(deck->device()));
    }
    connect(decks, &DeckManager::deviceConnected, this, [this](const DeckDevice *device) {
        m_core->device_connected(describe(device));
    });
    connect(decks, &DeckManager::deviceDisconnected, this, [this](const QString &id) {
        m_core->device_disconnected(text(id));
    });
    connect(decks, &DeckManager::wokeUp, this, [this] {
        m_core->woke_up();
    });
}

void PluginHost::start()
{
    m_started = true;
    describeDesktop();
    for (const PluginBackend *plugin : std::as_const(m_plugins)) {
        m_core->launch(text(plugin->manifest().uuid));
    }
    run();
}

void PluginHost::restart(const PluginBackend &plugin)
{
    describeDesktop();
    m_core->restart(text(plugin.manifest().uuid));
    run();
}

QList<PluginBackend *> PluginHost::plugins() const
{
    return m_plugins;
}

rust::Vec<core::PluginInfo> PluginHost::installed() const
{
    rust::Vec<core::PluginInfo> list;
    for (const PluginBackend *plugin : m_plugins) {
        const PluginManifest &manifest = plugin->manifest();
        list.push_back({Bridge::text(manifest.uuid), Bridge::text(manifest.name), Bridge::text(manifest.version)});
    }
    return list;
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
    PluginBackend *existing = plugin(package.manifest.uuid);
    const QString previous = existing ? existing->dir().absolutePath() : QString();
    if (existing) {
        const rust::String uuid = text(existing->manifest().uuid);
        detach(existing);
        m_core->unload(uuid); // waits until its program has ended
    }
    const QString folder = PluginInstaller::install(package, QDir(m_directory), error);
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
    const rust::String id = text(existing->manifest().uuid);
    detach(existing);
    m_core->uninstall(id);
    Q_EMIT pluginsChanged();
}

void PluginHost::setRestartDelays(const QList<std::chrono::milliseconds> &delays)
{
    rust::Vec<uint64_t> milliseconds;
    for (const auto delay : delays) {
        milliseconds.push_back(uint64_t(delay.count()));
    }
    m_core->set_restart_delays(std::move(milliseconds));
}

core::Event PluginHost::find(const rust::String &context) const
{
    const auto event = m_decks && !context.empty() ? m_decks->find(text(context)) : std::nullopt;
    if (event) {
        return Convert::event(*event);
    }
    core::Event none;
    none.valid = false;
    none.context = context;
    return none;
}

std::optional<PluginHost::SettingsPage> PluginHost::openPage(const QString &context)
{
    describeDesktop();
    const core::SettingsPage page = m_core->open_page(find(text(context)));
    if (page.file.empty()) {
        return std::nullopt;
    }
    return SettingsPage{QUrl::fromLocalFile(text(page.file)), text(page.script), text(page.plugin)};
}

void PluginHost::closePage(const QString &context)
{
    m_core->close_page(find(text(context)));
}

bool PluginHost::openDeepLink(const QUrl &url)
{
    return m_core->open_deep_link(text(url.toString(QUrl::FullyEncoded)));
}

void PluginHost::receive()
{
    for (int i = 0; i < BatchSize && m_core->next(); ++i) {
        m_core->handle(find(m_core->context()));
        run();
    }
}

void PluginHost::run()
{
    const auto effects = m_core->take_effects();
    for (const core::HostEffect &effect : effects) {
        carryOut(effect);
    }
}

void PluginHost::carryOut(const core::HostEffect &effect)
{
    PluginBackend *plugin = this->plugin(text(effect.plugin));
    if (!plugin) {
        return;
    }
    const QString context = text(effect.context);
    switch (effect.kind) {
    case core::HostEffectKind::None:
        break;
    case core::HostEffectKind::StatusChanged:
        Q_EMIT plugin->statusChanged();
        break;
    case core::HostEffectKind::KeysWanted: {
        const auto decks = m_decks ? m_decks->decks() : QList<DeckController *>();
        for (DeckController *deck : decks) {
            const auto visible = deck->visible();
            for (const ActionEvent &event : visible) {
                if (plugin->manifest().action(event.action)) {
                    plugin->appear(event);
                }
            }
        }
        break;
    }
    case core::HostEffectKind::Title:
        Q_EMIT plugin->titleRequested(context, text(effect.text), effect.value);
        break;
    case core::HostEffectKind::Image:
        Q_EMIT plugin->imageRequested(context, text(effect.text), effect.value);
        break;
    case core::HostEffectKind::State:
        Q_EMIT plugin->stateRequested(context, effect.value);
        break;
    case core::HostEffectKind::Feedback:
        Q_EMIT plugin->feedbackRequested(context, effect.value != 0);
        break;
    case core::HostEffectKind::StripValues:
        Q_EMIT plugin->stripRequested(context, Bridge::json(effect.text));
        break;
    case core::HostEffectKind::StripLayout:
        Q_EMIT plugin->stripLayoutRequested(context, text(effect.text));
        break;
    case core::HostEffectKind::DialHints:
        Q_EMIT plugin->dialHintsRequested(context, text(effect.text).split(u'\n'));
        break;
    case core::HostEffectKind::Settings:
        Q_EMIT plugin->settingsRequested(context, Bridge::json(effect.text));
        break;
    case core::HostEffectKind::Resources:
        Q_EMIT plugin->resourcesRequested(context, Bridge::json(effect.text));
        break;
    case core::HostEffectKind::ShowApp:
        plugin->showApp(context, text(effect.text), effect.value != 0);
        break;
    case core::HostEffectKind::CloseApp:
        Q_EMIT plugin->viewCloseRequested(context);
        break;
    case core::HostEffectKind::SwitchProfile:
        switchProfile(plugin, effect);
        break;
    case core::HostEffectKind::OpenUrl:
        if (const QUrl url(text(effect.text)); PluginProtocol::mayOpen(url)) {
            Q_EMIT openUrlRequested(url);
        } else {
            m_core->note(effect.plugin, text(u"Did not open an address that is neither web nor mail: "_s + url.toString().left(200)));
        }
        break;
    }
}

void PluginHost::switchProfile(PluginBackend *plugin, const core::HostEffect &effect)
{
    const QString device = text(effect.context);
    const QString wanted = text(effect.text);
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
        m_core->note(effect.plugin, text(u"There is no profile named “%1” to switch to."_s.arg(wanted)));
        return;
    }
    if (target != current) {
        deck->switchProfile(target);
        m_previousProfiles.insert(device, current);
    }
    if (effect.value >= 0) {
        deck->goToPage(deck->profile().pageOrder().value(effect.value));
    }
}

QString PluginHost::profileFor(PluginBackend *plugin, DeckController *deck, const QString &name)
{
    if (const QString file = plugin->manifest().profiles.value({name, deck->device()->model().kind}); !file.isEmpty()) {
        const ElgatoProfile bundled = ElgatoProfile::read(plugin->dir().filePath(file), *deck->device(), *m_registry, *m_decks->store());
        if (bundled.error == ElgatoProfile::Error::None) {
            // The ID in the file stays the same, so this is only added once.
            const Profile &profile = bundled.profiles.first();
            deck->addProfile(profile);
            return profile.id;
        }
        m_core->note(text(plugin->manifest().uuid), text(u"The profile “%1” cannot be read: %2"_s.arg(name, bundled.detail)));
    }
    const auto it = std::ranges::find(deck->profiles(), name.section(u'/', -1), &Profile::name);
    return it == deck->profiles().end() ? QString() : it->id;
}
