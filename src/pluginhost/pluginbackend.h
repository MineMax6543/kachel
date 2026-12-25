// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "pluginhost/pluginlog.h"
#include "pluginhost/pluginmanifest.h"
#include "pluginhost/pluginprocess.h"

#include <QElapsedTimer>
#include <QTimer>

#include <memory>

class PluginHost;

/** One installed plugin: keeps its program running and passes the events of its keys on. */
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
    ~PluginBackend() override;

    static QString idFor(const QString &uuid);

    QString id() const override;
    QString category() const override;
    QList<ActionDefinition> actions() const override;
    QString resolveImage(const QString &image) const override;
    bool hasSettingsPage(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void keyUp(const ActionEvent &event) override;
    void settingsEdited(const ActionEvent &event) override;
    void titleEdited(const ActionEvent &event) override;

    const PluginManifest &manifest() const;
    const QDir &dir() const;
    Status status() const;
    /** Why the plugin is not running, for the user. */
    QString problem() const;
    PluginLog &log();

    void launch();
    /** Starts over, also after giving up. Waits until the current program has ended. */
    void restart();
    /** Ends the program without waiting for it. */
    void requestStop();

    /** The ID this run of the program registers with; empty while it is not running. */
    const QString &connection() const;
    void handleRegistered();
    void handleClosed();
    /** Sends a message, or drops it if the plugin is not connected. */
    void send(const QJsonObject &message);
    void sendKeyEvent(QLatin1StringView name, const ActionEvent &event, const QString &requestId = {});
    bool isMultiState(const QString &action) const;

Q_SIGNALS:
    void statusChanged();

private:
    void handleFinished(bool crashed);
    void fail(const QString &problem);
    void setStatus(Status status);

    const PluginManifest m_manifest;
    const QDir m_dir;
    PluginHost *const m_host;
    PluginLog m_log;
    std::unique_ptr<PluginProcess> m_process;
    QString m_connection;
    Status m_status = Status::Stopped;
    QString m_problem;
    QTimer m_restart;
    QTimer m_registration;
    QElapsedTimer m_running; ///< since the plugin registered
    int m_failures = 0;
};
