// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginmanifest.h"

#include "core/convert.h"

#include <algorithm>

using Bridge::text;

core::Manifest PluginManifest::toCore() const
{
    core::Manifest manifest{
        .uuid = text(uuid),
        .name = text(name),
        .version = text(version),
        .author = text(author),
        .description = text(description),
        .icon = text(icon),
        .category = text(category),
        .category_icon = text(categoryIcon),
        .kind = core::PluginKind(kind),
        .code_path = text(codePath),
        .node_version = text(nodeVersion),
        .actions = {},
        .profiles = {},
    };
    for (const ActionDefinition &action : actions) {
        manifest.actions.push_back(Convert::action(action));
    }
    for (auto it = profiles.begin(); it != profiles.end(); ++it) {
        manifest.profiles.push_back({text(it.key().first), it.key().second, text(it.value())});
    }
    return manifest;
}

PluginManifest PluginManifest::fromCore(const core::Manifest &manifest)
{
    PluginManifest converted{
        .uuid = text(manifest.uuid),
        .name = text(manifest.name),
        .version = text(manifest.version),
        .author = text(manifest.author),
        .description = text(manifest.description),
        .icon = text(manifest.icon),
        .category = text(manifest.category),
        .categoryIcon = text(manifest.category_icon),
        .kind = Kind(manifest.kind),
        .codePath = text(manifest.code_path),
        .nodeVersion = text(manifest.node_version),
    };
    for (const core::Action &action : manifest.actions) {
        converted.actions.append(Convert::action(action));
    }
    for (const core::BundledProfile &profile : manifest.profiles) {
        converted.profiles.insert({text(profile.name), profile.device}, text(profile.file));
    }
    return converted;
}

static PluginManifest::Result convert(const core::ManifestResult &result)
{
    return {PluginManifest::fromCore(result.manifest), PluginManifest::Error(result.error), text(result.detail)};
}

const ActionDefinition *PluginManifest::action(const QString &uuid) const
{
    // UUIDs are compared without case: some plugins are inconsistent about it.
    const auto it = std::ranges::find_if(actions, [&uuid](const ActionDefinition &action) {
        return action.uuid.compare(uuid, Qt::CaseInsensitive) == 0;
    });
    return it == actions.end() ? nullptr : &*it;
}

PluginManifest::Result PluginManifest::load(const QDir &pluginDir)
{
    return convert(core::load_manifest(text(pluginDir.absolutePath())));
}

void PluginManifest::translate(const QByteArray &json)
{
    core::Manifest manifest = toCore();
    core::translate_manifest(manifest, Bridge::bytes(json));
    *this = fromCore(manifest);
}

PluginManifest::Result PluginManifest::parse(const QByteArray &json, const QString &fallbackUuid)
{
    return convert(core::parse_manifest(Bridge::bytes(json), text(fallbackUuid)));
}
