// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginprotocol.h"

#include <QGuiApplication>
#include <QLocale>
#include <QPalette>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
// Plugins switch features on and off by the version of Elgato's app they think they talk to.
constexpr QLatin1StringView EmulatedVersion{"7.1.0.0"};
constexpr int DeviceTypeXl = 2;

QJsonObject deviceInfo(const PluginProtocol::Device &device)
{
    return {{u"name"_s, device.name}, {u"size"_s, QJsonObject{{u"columns"_s, device.columns}, {u"rows"_s, device.rows}}}, {u"type"_s, DeviceTypeXl}};
}

QString fontStyle(const TitleStyle &style)
{
    if (style.bold) {
        return style.italic ? u"Bold Italic"_s : u"Bold"_s;
    }
    return style.italic ? u"Italic"_s : u"Regular"_s;
}
}

QString PluginProtocol::language()
{
    const QStringList languages = QLocale().uiLanguages(QLocale::TagSeparator::Underscore);
    for (const QString &language : languages) {
        if (language.startsWith("zh_Hant"_L1) || language == "zh_TW"_L1) {
            return u"zh_TW"_s;
        }
        for (const auto known : {"zh"_L1, "de"_L1, "en"_L1, "es"_L1, "fr"_L1, "ja"_L1, "ko"_L1}) {
            if (language == known || language.startsWith(known + u'_')) {
                return known == "zh"_L1 ? u"zh_CN"_s : QString(known);
            }
        }
    }
    return u"en"_s;
}

QJsonObject PluginProtocol::info(const PluginManifest &manifest, const QList<Device> &devices)
{
    QJsonArray deviceArray;
    for (const Device &device : devices) {
        QJsonObject json = deviceInfo(device);
        json.insert(u"id"_s, device.id);
        deviceArray.append(json);
    }
    const QString accent = QGuiApplication::palette().color(QPalette::Highlight).name().toUpper() + "FF"_L1;
    return {
        {u"application"_s,
         QJsonObject{
             {u"font"_s, u"sans-serif"_s},
             {u"language"_s, language()},
             {u"platform"_s, u"linux"_s},
             {u"platformVersion"_s, QSysInfo::kernelVersion()},
             {u"version"_s, EmulatedVersion},
         }},
        {u"colors"_s,
         QJsonObject{
             {u"buttonMouseOverBackgroundColor"_s, u"#464646FF"_s},
             {u"buttonPressedBackgroundColor"_s, u"#303030FF"_s},
             {u"buttonPressedBorderColor"_s, u"#646464FF"_s},
             {u"buttonPressedTextColor"_s, u"#969696FF"_s},
             {u"highlightColor"_s, accent},
         }},
        {u"devicePixelRatio"_s, 2},
        {u"devices"_s, deviceArray},
        {u"plugin"_s, QJsonObject{{u"uuid"_s, manifest.uuid}, {u"version"_s, manifest.version}}},
    };
}

QJsonObject PluginProtocol::deviceDidConnect(const Device &device)
{
    return {{u"event"_s, u"deviceDidConnect"_s}, {u"device"_s, device.id}, {u"deviceInfo"_s, deviceInfo(device)}};
}

QJsonObject PluginProtocol::deviceDidDisconnect(const QString &id)
{
    return {{u"event"_s, u"deviceDidDisconnect"_s}, {u"device"_s, id}};
}

QJsonObject PluginProtocol::plainEvent(QLatin1StringView name, const ActionEvent &event)
{
    return {{u"event"_s, name}, {u"action"_s, event.action}, {u"context"_s, event.context}, {u"device"_s, event.device}};
}

QJsonObject PluginProtocol::keyEvent(QLatin1StringView name, const ActionEvent &event, bool multiState)
{
    QJsonObject payload{
        {u"controller"_s, u"Keypad"_s},
        {u"coordinates"_s, QJsonObject{{u"column"_s, event.column}, {u"row"_s, event.row}}},
        {u"isInMultiAction"_s, false},
        {u"resources"_s, event.resources},
        {u"settings"_s, event.settings},
    };
    if (multiState) {
        payload.insert(u"state"_s, event.state);
    }
    QJsonObject message = plainEvent(name, event);
    message.insert(u"payload"_s, payload);
    return message;
}

QJsonObject PluginProtocol::titleParametersDidChange(const ActionEvent &event, bool multiState)
{
    const auto alignment = [&event] {
        switch (event.style.alignment) {
        case TitleStyle::Alignment::Top:
            return u"top"_s;
        case TitleStyle::Alignment::Middle:
            return u"middle"_s;
        case TitleStyle::Alignment::Bottom:
            break;
        }
        return u"bottom"_s;
    };
    QJsonObject message = keyEvent("titleParametersDidChange"_L1, event, multiState);
    QJsonObject payload = message["payload"_L1].toObject();
    payload.insert(u"title"_s, event.title);
    payload.insert(u"titleParameters"_s,
                   QJsonObject{
                       {u"fontFamily"_s, event.style.family},
                       {u"fontSize"_s, event.style.size},
                       {u"fontStyle"_s, fontStyle(event.style)},
                       {u"fontUnderline"_s, event.style.underline},
                       {u"showTitle"_s, event.style.visible},
                       {u"titleAlignment"_s, alignment()},
                       {u"titleColor"_s, event.style.color.name()},
                   });
    message.insert(u"payload"_s, payload);
    return message;
}

QJsonObject PluginProtocol::didReceiveGlobalSettings(const QJsonObject &settings)
{
    return {{u"event"_s, u"didReceiveGlobalSettings"_s}, {u"payload"_s, QJsonObject{{u"settings"_s, settings}}}};
}

std::optional<PluginProtocol::DeepLink> PluginProtocol::parseDeepLink(const QUrl &url)
{
    constexpr QLatin1StringView prefix{"streamdeck://plugins/message/"};
    const QString text = url.toString(QUrl::FullyEncoded);
    if (!text.startsWith(prefix, Qt::CaseInsensitive)) {
        return std::nullopt;
    }
    const QString rest = text.sliced(prefix.size());
    const auto end = std::ranges::find_if(rest, [](QChar c) {
        return c == u'/' || c == u'?' || c == u'#';
    });
    const qsizetype length = end - rest.begin();
    if (length == 0) {
        return std::nullopt;
    }
    QString remainder = rest.sliced(length);
    if (remainder.startsWith(u'/')) {
        remainder.remove(0, 1);
    }
    return DeepLink{rest.left(length), remainder};
}

bool PluginProtocol::mayOpen(const QUrl &url)
{
    const QString scheme = url.scheme();
    return url.isValid() && (scheme == "http"_L1 || scheme == "https"_L1 || scheme == "mailto"_L1);
}
