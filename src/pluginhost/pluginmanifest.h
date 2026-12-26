// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"
#include "core/actiondefinition.h"

#include <QByteArray>
#include <QDir>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

/** What a plugin says about itself in manifest.json, reduced to what this host uses. */
struct PluginManifest {
    enum class Kind { Node, Html, Native };
    enum class Error {
        None,
        Missing, ///< no manifest.json
        Encrypted, ///< protected by Elgato, only their app can run it
        Invalid, ///< not a usable manifest
        WindowsOnly, ///< only ships programs for Windows or macOS
    };

    QString uuid;
    QString name;
    QString version;
    QString author;
    QString description;
    QString icon;
    QString category;
    QString categoryIcon;
    Kind kind = Kind::Node;
    QString codePath; ///< relative to the plugin and inside it
    QString nodeVersion;
    QList<ActionDefinition> actions;
    /** Files with profiles, relative to the plugin, by the name it uses and the type of deck. */
    QHash<std::pair<QString, int>, QString> profiles;

    const ActionDefinition *action(const QString &uuid) const;

    struct Result;
    /** @p pluginDir is the *.sdPlugin folder. */
    static Result load(const QDir &pluginDir);
    /** Replaces names and tooltips with those of a translation file, such as de.json. */
    void translate(const QByteArray &json);
    static Result parse(const QByteArray &json, const QString &fallbackUuid);

    core::Manifest toCore() const;
    static PluginManifest fromCore(const core::Manifest &manifest);
};

struct PluginManifest::Result {
    PluginManifest manifest;
    Error error = Error::None;
    QString detail; ///< technical detail for the log

    explicit operator bool() const
    {
        return error == Error::None;
    }
};
