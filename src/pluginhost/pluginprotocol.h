// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "pluginhost/pluginmanifest.h"

#include <QJsonArray>
#include <QUrl>

#include <optional>

/** Builds the messages of the Stream Deck plugin protocol. See docs/protocol.md. */
namespace PluginProtocol
{
struct Device {
    QString id;
    QString name;
    int columns = 0;
    int rows = 0;
};

/** The language to ask plugins for, one of those they can be translated to. */
QString language();
/** The -info argument of plugins and settings pages. */
QJsonObject info(const PluginManifest &manifest, const QList<Device> &devices);
QJsonObject deviceDidConnect(const Device &device);
QJsonObject deviceDidDisconnect(const QString &id);
/** An event about a key. @p multiState: whether the action has more than one state. */
QJsonObject keyEvent(QLatin1StringView name, const ActionEvent &event, bool multiState);
/** An event about a key that carries nothing but its identity. */
QJsonObject plainEvent(QLatin1StringView name, const ActionEvent &event);
QJsonObject titleParametersDidChange(const ActionEvent &event, bool multiState);
QJsonObject didReceiveGlobalSettings(const QJsonObject &settings);

struct DeepLink {
    QString plugin;
    QString url; ///< what follows the plugin's ID
};
/** Reads streamdeck://plugins/message/<plugin>/<url>. */
std::optional<DeepLink> parseDeepLink(const QUrl &url);
/** Whether plugins may have this address opened: only web and mail addresses. */
bool mayOpen(const QUrl &url);
}
