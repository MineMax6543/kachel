// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginmanifest.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
int toInt(const QJsonValue &value)
{
    // FontSize appears both as a number and as a string in the wild.
    return value.isString() ? value.toString().toInt() : value.toInt();
}

StateDefinition parseState(const QJsonObject &json)
{
    StateDefinition state;
    state.image = json["Image"_L1].toString();
    state.name = json["Name"_L1].toString();
    state.title = json["Title"_L1].toString();
    state.showTitle = json["ShowTitle"_L1].toBool(true);
    state.titleAlignment = json["TitleAlignment"_L1].toString();
    state.titleColor = json["TitleColor"_L1].toString();
    state.fontFamily = json["FontFamily"_L1].toString();
    state.fontSize = toInt(json["FontSize"_L1]);
    state.fontStyle = json["FontStyle"_L1].toString();
    state.fontUnderline = json["FontUnderline"_L1].toBool();
    return state;
}

ActionDefinition parseAction(const QJsonObject &json, const QString &defaultInspector)
{
    ActionDefinition action;
    action.uuid = json["UUID"_L1].toString();
    action.name = json["Name"_L1].toString();
    action.icon = json["Icon"_L1].toString();
    action.tooltip = json["Tooltip"_L1].toString();
    action.propertyInspector = json["PropertyInspectorPath"_L1].toString(defaultInspector);
    action.userTitleEnabled = json["UserTitleEnabled"_L1].toBool(true);
    action.automaticStates = !json["DisableAutomaticStates"_L1].toBool(false);
    action.visible = json["VisibleInActionsList"_L1].toBool(true);
    if (const QJsonValue controllers = json["Controllers"_L1]; controllers.isArray()) {
        action.supportsKeys = controllers.toArray().contains("Keypad"_L1);
    }
    const QJsonArray states = json["States"_L1].toArray();
    for (const QJsonValue &state : states) {
        action.states.append(parseState(state.toObject()));
    }
    return action;
}

PluginManifest::Result withCodePath(PluginManifest manifest, const QString &path)
{
    manifest.codePath = QDir::cleanPath(path);
    if (QDir::isAbsolutePath(manifest.codePath) || manifest.codePath.startsWith(".."_L1)) {
        return {{}, PluginManifest::Error::Invalid, u"CodePath points outside of the plugin"_s};
    }
    return {manifest, PluginManifest::Error::None, {}};
}

QString linuxCodePath(const QJsonObject &json)
{
    // Not part of Elgato's SDK; OpenDeck introduced both keys for Linux builds.
    const QString triple = QSysInfo::buildCpuArchitecture() + "-unknown-linux-gnu"_L1;
    const QString byTriple = json["CodePaths"_L1].toObject()[triple].toString();
    return byTriple.isEmpty() ? json["CodePathLin"_L1].toString() : byTriple;
}

bool hasSuffix(const QString &path, std::initializer_list<QLatin1StringView> suffixes)
{
    return std::ranges::any_of(suffixes, [&path](QLatin1StringView suffix) {
        return path.endsWith(suffix, Qt::CaseInsensitive);
    });
}
}

const ActionDefinition *PluginManifest::action(const QString &uuid) const
{
    // UUIDs are compared without case: some plugins are inconsistent about it.
    const auto it = std::ranges::find_if(actions, [&uuid](const ActionDefinition &action) {
        return action.uuid.compare(uuid, Qt::CaseInsensitive) == 0;
    });
    return it == actions.end() ? nullptr : &*it;
}

void PluginManifest::translate(const QByteArray &json)
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const auto replace = [](QString &text, const QJsonObject &from, QLatin1StringView key) {
        if (const QString translated = from[key].toString(); !translated.isEmpty()) {
            text = translated;
        }
    };
    const bool ownCategory = category != name;
    replace(name, root, "Name"_L1);
    replace(description, root, "Description"_L1);
    if (ownCategory || root.contains("Category"_L1)) {
        replace(category, root, "Category"_L1);
    } else {
        category = name;
    }
    for (ActionDefinition &action : actions) {
        const QJsonObject texts = root[action.uuid].toObject();
        replace(action.name, texts, "Name"_L1);
        replace(action.tooltip, texts, "Tooltip"_L1);
        const QJsonArray states = texts["States"_L1].toArray();
        for (qsizetype i = 0; i < std::min(states.size(), action.states.size()); ++i) {
            replace(action.states[i].name, states[i].toObject(), "Name"_L1);
            replace(action.states[i].title, states[i].toObject(), "Title"_L1);
        }
    }
}

PluginManifest::Result PluginManifest::load(const QDir &pluginDir)
{
    QFile file(pluginDir.filePath(u"manifest.json"_s));
    if (!file.open(QIODevice::ReadOnly)) {
        return {{}, Error::Missing, file.errorString()};
    }
    QString folder = pluginDir.dirName();
    if (folder.endsWith(".sdPlugin"_L1, Qt::CaseInsensitive)) {
        folder.chop(9);
    }
    return parse(file.readAll(), folder);
}

PluginManifest::Result PluginManifest::parse(const QByteArray &json, const QString &fallbackUuid)
{
    if (json.startsWith("ELGATO")) {
        return {{}, Error::Encrypted, u"The manifest is encrypted"_s};
    }
    QByteArray text = json;
    if (text.startsWith("\xef\xbb\xbf")) {
        text.remove(0, 3); // Qt rejects a byte order mark
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(text, &parseError);
    if (!document.isObject()) {
        return {{}, Error::Invalid, parseError.errorString()};
    }
    const QJsonObject root = document.object();

    PluginManifest manifest;
    manifest.uuid = root["UUID"_L1].toString(fallbackUuid);
    manifest.name = root["Name"_L1].toString();
    manifest.version = root["Version"_L1].toString();
    manifest.author = root["Author"_L1].toString();
    manifest.description = root["Description"_L1].toString();
    manifest.icon = root["Icon"_L1].toString();
    manifest.category = root["Category"_L1].toString(manifest.name);
    manifest.categoryIcon = root["CategoryIcon"_L1].toString();
    manifest.nodeVersion = root["Nodejs"_L1].toObject()["Version"_L1].toString();

    const QJsonArray profiles = root["Profiles"_L1].toArray();
    for (const QJsonValue &value : profiles) {
        constexpr int Xl = 2;
        const QString name = value["Name"_L1].toString();
        const QString path = QDir::cleanPath(name + ".streamDeckProfile"_L1);
        if (value["DeviceType"_L1].toInt() == Xl && !QDir::isAbsolutePath(path) && !path.startsWith(".."_L1)) {
            manifest.profiles.insert(name, path);
        }
    }

    const QString inspector = root["PropertyInspectorPath"_L1].toString();
    const QJsonArray actions = root["Actions"_L1].toArray();
    for (const QJsonValue &value : actions) {
        ActionDefinition action = parseAction(value.toObject(), inspector);
        if (!action.uuid.isEmpty()) {
            manifest.actions.append(std::move(action));
        }
    }
    if (manifest.uuid.isEmpty() || manifest.name.isEmpty() || manifest.actions.isEmpty()) {
        return {{}, Error::Invalid, u"UUID, Name or Actions is missing"_s};
    }
    // The UUID becomes a file name.
    static const QRegularExpression validUuid(u"^[A-Za-z0-9_-][A-Za-z0-9._-]{0,127}$"_s);
    if (!validUuid.match(manifest.uuid).hasMatch()) {
        return {{}, Error::Invalid, u"The UUID contains characters that are not allowed"_s};
    }

    if (const QString path = linuxCodePath(root); !path.isEmpty()) {
        manifest.kind = Kind::Native;
        return withCodePath(manifest, path);
    }
    // The per-system paths may still point at a script that runs anywhere.
    for (const auto key : {"CodePath"_L1, "CodePathWin"_L1, "CodePathMac"_L1}) {
        const QString path = root[key].toString();
        if (hasSuffix(path, {".js"_L1, ".mjs"_L1, ".cjs"_L1})) {
            manifest.kind = Kind::Node;
        } else if (hasSuffix(path, {".html"_L1, ".htm"_L1})) {
            manifest.kind = Kind::Html;
        } else {
            continue;
        }
        return withCodePath(manifest, path);
    }
    return {manifest, Error::WindowsOnly, u"No script or Linux program in CodePath"_s};
}
