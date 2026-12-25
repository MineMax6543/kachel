// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginhost/pluginmanifest.h"

#include <QDeadlineTimer>
#include <QJsonObject>
#include <QObject>
#include <QProcess>

/** Runs the program of a plugin. HTML plugins run in a small browser of their own. */
class PluginProcess : public QObject
{
    Q_OBJECT
public:
    struct Launch {
        QDir pluginDir;
        PluginManifest manifest;
        quint16 port = 0;
        QString id; ///< the ID the plugin registers with
        QJsonObject info;
        QString webHost; ///< the program that runs HTML plugins
    };

    static constexpr QLatin1StringView RegisterEvent{"registerPlugin"};

    explicit PluginProcess(QObject *parent = nullptr);
    /** Stops the plugin and waits until it is gone. */
    ~PluginProcess() override;

    bool start(const Launch &launch, QString *error = nullptr);
    /** Asks the plugin to end and kills it a moment later if it does not. */
    void requestStop();

    static QStringList arguments(const Launch &launch);
    /** Version of the installed Node.js, or an empty string. */
    static QString nodeVersion();

Q_SIGNALS:
    void output(const QByteArray &text);
    void finished(bool crashed);

private:
    QProcess m_process;
    QDeadlineTimer m_stopDeadline{QDeadlineTimer::Forever};
};
