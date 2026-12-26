// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "pluginhost/pluginmanifest.h"

class PluginHost;

/** The log of one plugin: its own output and what the app has to say about it. */
class PluginLog
{
public:
    explicit PluginLog(const QString &path);
    QString path() const;

private:
    QString m_path;
};

/** The actions of one installed plugin. Its program is run by the core. */
class PluginBackend : public ActionBackend
{
    Q_OBJECT
public:
    enum class Status {
        Stopped,
        Starting, ///< started, but not connected yet
        Running,
        Waiting, ///< ended unexpectedly, will be started again
        Failed, ///< given up
    };
    Q_ENUM(Status)

    PluginBackend(const PluginManifest &manifest, const QDir &dir, PluginHost *host);

    static QString idFor(const QString &uuid);

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QString resolveImage(const QString &image) const override;
    bool hasSettingsPage(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void keyUp(const ActionEvent &event) override;
    void dialTurned(const ActionEvent &event, int ticks, bool pressed) override;
    void dialTouched(const ActionEvent &event, bool hold, QPoint position) override;
    QJsonObject dialLayout(const QString &file) const override;
    void settingsEdited(const ActionEvent &event) override;
    void titleEdited(const ActionEvent &event) override;
    void viewKeyDown(const QString &context, const QString &key) override;
    void viewKeyTapped(const QString &context, const QString &key) override;
    void viewKeyLongPressed(const QString &context, const QString &key) override;
    void viewPopoutClosed(const QString &context) override;
    void viewKeyUp(const QString &context) override;
    bool viewBack(const QString &context) override;
    void viewClosed(const QString &context) override;

    const PluginManifest &manifest() const;
    const QDir &dir() const;
    Status status() const;
    /** Why the plugin is not running, for the user. */
    QString problem() const;
    PluginLog log() const;
    /** Shows what the plugin has put on this page of its deck app. */
    void showApp(const QString &context, const QString &page, bool returns);
    /** Starts over, also after giving up. Waits until the current program has ended. */
    void restart();

Q_SIGNALS:
    void statusChanged();

private:
    void sendKeyEvent(const char *name, const ActionEvent &event);
    bool isDeckApp(const ActionEvent &event) const;
    void openApp(const ActionEvent &event);

    const PluginManifest m_manifest;
    const QDir m_dir;
    const rust::String m_uuid;
    PluginHost *const m_host;
};
