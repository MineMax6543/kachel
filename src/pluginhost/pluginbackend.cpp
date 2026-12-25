// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginbackend.h"

#include "pluginhost/pluginhost.h"
#include "pluginhost/pluginprotocol.h"
#include "pluginhost/pluginserver.h"

#include <KLocalizedString>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr auto RegistrationTimeout = 30s;
/** A plugin that ran this long starts over with short delays. */
constexpr auto StableAfter = 60s;
}

PluginBackend::PluginBackend(const PluginManifest &manifest, const QDir &dir, PluginHost *host)
    : m_manifest(manifest)
    , m_dir(dir)
    , m_host(host)
    , m_log(QDir(host->paths().logs).filePath(manifest.uuid + ".log"_L1))
{
    m_restart.setSingleShot(true);
    connect(&m_restart, &QTimer::timeout, this, &PluginBackend::launch);
    m_registration.setSingleShot(true);
    m_registration.setInterval(RegistrationTimeout);
    connect(&m_registration, &QTimer::timeout, this, [this] {
        m_log.note(u"The plugin did not connect in time."_s);
        m_process->requestStop();
    });
}

PluginBackend::~PluginBackend()
{
    if (!m_connection.isEmpty()) {
        m_host->server().forget(m_connection);
    }
}

QString PluginBackend::idFor(const QString &uuid)
{
    return "plugin:"_L1 + uuid;
}

QString PluginBackend::id() const
{
    return idFor(m_manifest.uuid);
}

QString PluginBackend::category() const
{
    return m_manifest.category;
}

QList<ActionDefinition> PluginBackend::actions() const
{
    return m_manifest.actions;
}

QString PluginBackend::resolveImage(const QString &image) const
{
    if (image.isEmpty() || image.startsWith("data:"_L1) || image.trimmed().startsWith(u'<')) {
        return image;
    }
    return m_dir.absoluteFilePath(image);
}

bool PluginBackend::hasSettingsPage(const QString &action) const
{
    const ActionDefinition *definition = m_manifest.action(action);
    return definition && !definition->propertyInspector.isEmpty();
}

void PluginBackend::appear(const ActionEvent &event)
{
    sendKeyEvent("willAppear"_L1, event);
    titleEdited(event);
}

void PluginBackend::disappear(const ActionEvent &event)
{
    sendKeyEvent("willDisappear"_L1, event);
}

void PluginBackend::keyDown(const ActionEvent &event)
{
    sendKeyEvent("keyDown"_L1, event);
}

void PluginBackend::keyUp(const ActionEvent &event)
{
    sendKeyEvent("keyUp"_L1, event);
}

void PluginBackend::settingsEdited(const ActionEvent &event)
{
    sendKeyEvent("didReceiveSettings"_L1, event);
}

void PluginBackend::titleEdited(const ActionEvent &event)
{
    send(PluginProtocol::titleParametersDidChange(event, isMultiState(event.action)));
}

const PluginManifest &PluginBackend::manifest() const
{
    return m_manifest;
}

const QDir &PluginBackend::dir() const
{
    return m_dir;
}

PluginBackend::Status PluginBackend::status() const
{
    return m_status;
}

QString PluginBackend::problem() const
{
    return m_problem;
}

PluginLog &PluginBackend::log()
{
    return m_log;
}

const QString &PluginBackend::connection() const
{
    return m_connection;
}

void PluginBackend::setStatus(Status status)
{
    if (status != m_status) {
        m_status = status;
        Q_EMIT statusChanged();
    }
}

void PluginBackend::launch()
{
    m_restart.stop();
    if (m_process && !m_connection.isEmpty()) {
        return;
    }
    m_problem.clear();
    // Every run gets a new ID, so nothing meant for the previous one can reach it.
    m_connection = createId();
    m_host->server().expect(m_connection, PluginProcess::RegisterEvent);
    m_process = std::make_unique<PluginProcess>();
    connect(m_process.get(), &PluginProcess::output, this, [this](const QByteArray &text) {
        m_log.write(text);
    });
    connect(m_process.get(), &PluginProcess::finished, this, &PluginBackend::handleFinished);
    m_log.note(u"Starting version %1"_s.arg(m_manifest.version));
    QString error;
    if (!m_process->start({m_dir, m_manifest, m_host->server().port(), m_connection, PluginProtocol::info(m_manifest, m_host->devices()), m_host->paths().webHost}, &error)) {
        fail(error);
        return;
    }
    m_registration.start();
    setStatus(Status::Starting);
}

void PluginBackend::restart()
{
    requestStop();
    m_process.reset();
    m_failures = 0;
    launch();
}

void PluginBackend::requestStop()
{
    m_restart.stop();
    m_registration.stop();
    if (m_process) {
        m_process->disconnect(this);
        m_process->requestStop();
    }
    m_host->server().forget(m_connection);
    m_connection.clear();
    m_running.invalidate();
    setStatus(Status::Stopped);
}

void PluginBackend::handleRegistered()
{
    m_registration.stop();
    m_running.start();
    setStatus(Status::Running);
    // Decks first: plugins look up the deck of a key as soon as the key appears.
    const auto devices = m_host->devices();
    for (const auto &device : devices) {
        send(PluginProtocol::deviceDidConnect(device));
    }
    const auto events = m_host->visibleKeys(*this);
    for (const ActionEvent &event : events) {
        appear(event);
    }
}

void PluginBackend::handleClosed()
{
    // Without its connection the plugin is useless, whether or not it notices.
    if (m_process) {
        m_process->requestStop();
    }
}

void PluginBackend::handleFinished(bool crashed)
{
    m_registration.stop();
    m_host->server().forget(m_connection);
    m_connection.clear();
    if (m_running.isValid() && m_running.durationElapsed() > StableAfter) {
        m_failures = 0;
    }
    m_running.invalidate();
    const auto &delays = m_host->restartDelays();
    m_log.note(crashed ? u"The plugin crashed."_s : u"The plugin ended."_s);
    if (m_failures >= delays.size()) {
        fail(i18n("The plugin keeps crashing."));
        return;
    }
    m_restart.start(delays.at(m_failures++));
    setStatus(Status::Waiting);
}

void PluginBackend::fail(const QString &problem)
{
    m_log.note(problem);
    if (!m_connection.isEmpty()) {
        m_host->server().forget(m_connection);
        m_connection.clear();
    }
    m_problem = problem;
    setStatus(Status::Failed);
}

void PluginBackend::send(const QJsonObject &message)
{
    // Not queued: a key press must not take effect minutes later, when the plugin is back.
    if (m_status == Status::Running) {
        m_host->server().send(m_connection, message);
    }
}

void PluginBackend::sendKeyEvent(QLatin1StringView name, const ActionEvent &event, const QString &requestId)
{
    QJsonObject message = PluginProtocol::keyEvent(name, event, isMultiState(event.action));
    if (!requestId.isEmpty()) {
        message.insert(u"id"_s, requestId);
    }
    send(message);
}

bool PluginBackend::isMultiState(const QString &action) const
{
    const ActionDefinition *definition = m_manifest.action(action);
    return definition && definition->states.size() > 1;
}
