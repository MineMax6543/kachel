// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginprocess.h"

#include <KLocalizedString>

#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>

#include <chrono>
#include <csignal>
#include <sys/prctl.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr auto StopTimeout = 1500ms;

QString nodeProgram()
{
    return QStandardPaths::findExecutable(u"node"_s);
}
}

PluginProcess::PluginProcess(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::MergedChannels);
    m_process.setStandardInputFile(QProcess::nullDevice());
    // Plugins must not outlive the app, even if it crashes.
    m_process.setChildProcessModifier([] {
        ::prctl(PR_SET_PDEATHSIG, SIGTERM);
    });
    connect(&m_process, &QProcess::readyRead, this, [this] {
        Q_EMIT output(m_process.readAll());
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        Q_EMIT finished(status == QProcess::CrashExit || code != 0);
    });
}

PluginProcess::~PluginProcess()
{
    m_process.disconnect(this);
    requestStop();
    if (m_process.state() != QProcess::NotRunning && !m_process.waitForFinished(int(m_stopDeadline.remainingTime()))) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void PluginProcess::requestStop()
{
    if (m_process.state() == QProcess::NotRunning || !m_stopDeadline.isForever()) {
        return;
    }
    m_stopDeadline.setRemainingTime(StopTimeout);
    m_process.terminate();
    QTimer::singleShot(StopTimeout, this, [this] {
        m_process.kill();
    });
}

QString PluginProcess::nodeVersion()
{
    static const QString version = [] {
        QProcess node;
        node.start(nodeProgram(), {u"--version"_s});
        node.waitForFinished(3000);
        return QString::fromLatin1(node.readAllStandardOutput()).trimmed().remove(u'v');
    }();
    return version;
}

QStringList PluginProcess::arguments(const Launch &launch)
{
    QStringList arguments;
    const QString program = launch.pluginDir.absoluteFilePath(launch.manifest.codePath);
    if (launch.manifest.kind == PluginManifest::Kind::Node) {
        // Nodejs.Debug is ignored on purpose: it would open a debugger port for every plugin.
        arguments << u"--enable-source-maps"_s << u"--no-global-search-paths"_s << program;
    } else if (launch.manifest.kind == PluginManifest::Kind::Html) {
        arguments << launch.manifest.uuid << program;
    }
    arguments << u"-port"_s << QString::number(launch.port) //
              << u"-pluginUUID"_s << launch.id //
              << u"-registerEvent"_s << RegisterEvent //
              << u"-info"_s << QString::fromUtf8(QJsonDocument(launch.info).toJson(QJsonDocument::Compact));
    return arguments;
}

bool PluginProcess::start(const Launch &launch, QString *error)
{
    QString program;
    switch (launch.manifest.kind) {
    case PluginManifest::Kind::Node:
        program = nodeProgram();
        if (program.isEmpty()) {
            if (error) {
                *error = i18n("Node.js is not installed. Install the package “nodejs” to use this plugin.");
            }
            return false;
        }
        break;
    case PluginManifest::Kind::Html:
        program = launch.webHost;
        break;
    case PluginManifest::Kind::Native: {
        program = launch.pluginDir.absoluteFilePath(launch.manifest.codePath);
        // Zip files made on Windows lose the executable bit.
        QFile file(program);
        file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
        break;
    }
    }

    // Elgato's SDK finds manifest.json, translations and its log folder through this.
    m_process.setWorkingDirectory(launch.pluginDir.absolutePath());
    m_process.start(program, arguments(launch));
    if (!m_process.waitForStarted(5000)) {
        if (error) {
            *error = m_process.errorString();
        }
        return false;
    }
    return true;
}
