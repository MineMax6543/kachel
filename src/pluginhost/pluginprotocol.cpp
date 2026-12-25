// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginprotocol.h"

#include "core/convert.h"

#include <QLocale>

using namespace Qt::StringLiterals;
using Bridge::text;

QString PluginProtocol::language()
{
    return text(core::language(Bridge::list(QLocale().uiLanguages(QLocale::TagSeparator::Underscore))));
}

QJsonObject PluginProtocol::keyEvent(QLatin1StringView name, const ActionEvent &event, bool multiState)
{
    return Bridge::json(core::key_message(text(QString(name)), Convert::event(event), multiState));
}

QJsonObject PluginProtocol::titleParametersDidChange(const ActionEvent &event, bool multiState)
{
    return Bridge::json(core::title_message(Convert::event(event), multiState));
}

std::optional<PluginProtocol::DeepLink> PluginProtocol::parseDeepLink(const QUrl &url)
{
    const auto parts = core::parse_deep_link(text(url.toString(QUrl::FullyEncoded)));
    return parts.empty() ? std::nullopt : std::optional(DeepLink{text(parts[0]), text(parts[1])});
}

bool PluginProtocol::mayOpen(const QUrl &url)
{
    const QString scheme = url.scheme();
    return url.isValid() && (scheme == "http"_L1 || scheme == "https"_L1 || scheme == "mailto"_L1);
}
