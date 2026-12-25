// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <optional>

/** Parts of the Stream Deck plugin protocol. See docs/protocol.md; the core does the work. */
namespace PluginProtocol
{
/** The language to ask plugins for, one of those they can be translated to. */
QString language();
/** An event about a key. @p multiState: whether the action has more than one state. */
QJsonObject keyEvent(QLatin1StringView name, const ActionEvent &event, bool multiState);
QJsonObject titleParametersDidChange(const ActionEvent &event, bool multiState);

struct DeepLink {
    QString plugin;
    QString url; ///< what follows the plugin's ID
};
/** Reads streamdeck://plugins/message/<plugin>/<url>. */
std::optional<DeepLink> parseDeepLink(const QUrl &url);
/** Whether plugins may have this address opened: only web and mail addresses. */
bool mayOpen(const QUrl &url);
}
