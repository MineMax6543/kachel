// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginhost/plugininstaller.h"

#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration>

class PluginHost;

/** Installed plugins, installing new ones, and access to their settings pages. */
class PluginPanel : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    /** Objects with uuid, name, version, author, description, image, statusText, failed and problem. */
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)
    /** The plugin the user is asked about: name, version, author, description, update, notes. */
    Q_PROPERTY(QVariantMap candidate READ candidate NOTIFY candidateChanged)
    /** Why a file could not be installed: title and text. */
    Q_PROPERTY(QVariantMap failure READ failure NOTIFY failureChanged)
public:
    explicit PluginPanel(PluginHost *host, QObject *parent = nullptr);

    QVariantList installed() const;
    QVariantMap candidate() const;
    QVariantMap failure() const;

    static bool isPluginFile(const QUrl &file);

    /** Checks a plugin file, then sets either candidate or failure. */
    Q_INVOKABLE void open(const QUrl &file);
    Q_INVOKABLE void installCandidate();
    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void remove(const QString &uuid);
    Q_INVOKABLE void restart(const QString &uuid);
    Q_INVOKABLE void showLog(const QString &uuid);

    /** What the settings page of a key needs: url, script and plugin. Empty if it has none. */
    Q_INVOKABLE QVariantMap openPage(const QString &context);
    Q_INVOKABLE void closePage(const QString &context);
    /** Opens a web or mail address outside of the app. */
    Q_INVOKABLE void openExternally(const QUrl &url);

Q_SIGNALS:
    void installedChanged();
    void candidateChanged();
    void failureChanged();

private:
    void fail(const QString &title, const QString &text);

    PluginHost *const m_host;
    PluginPackage m_package;
    QVariantMap m_candidate;
    QVariantMap m_failure;
};
