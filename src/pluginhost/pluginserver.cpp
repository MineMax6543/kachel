// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginserver.h"

#include <QJsonDocument>
#include <QLoggingCategory>
#include <QTimer>
#include <QWebSocket>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcServer, "kachel.pluginserver", QtInfoMsg)

namespace
{
constexpr auto RegistrationTimeout = 10s;
// Animated images arrive as base64, so leave room, but don't accept unlimited data.
constexpr quint64 MaxMessageSize = 32 * 1024 * 1024;
}

PluginServer::PluginServer(QObject *parent)
    : QObject(parent)
    , m_server(u"kachel"_s, QWebSocketServer::NonSecureMode)
{
    connect(&m_server, &QWebSocketServer::newConnection, this, &PluginServer::accept);
}

PluginServer::~PluginServer()
{
    const auto sockets = m_sockets.keys();
    m_sockets.clear();
    for (QWebSocket *socket : sockets) {
        socket->disconnect(this);
        delete socket;
    }
}

bool PluginServer::listen()
{
    return m_server.listen(QHostAddress::LocalHost);
}

quint16 PluginServer::port() const
{
    return m_server.serverPort();
}

void PluginServer::expect(const QString &id, const QString &registerEvent)
{
    Q_ASSERT(!id.isEmpty());
    m_peers[id].registerEvent = registerEvent;
}

void PluginServer::forget(const QString &id)
{
    const Peer peer = m_peers.take(id);
    if (peer.socket) {
        m_sockets.insert(peer.socket, {});
        peer.socket->close();
    }
}

bool PluginServer::isRegistered(const QString &id) const
{
    const auto it = m_peers.constFind(id);
    return it != m_peers.cend() && it->socket;
}

void PluginServer::send(const QString &id, const QJsonObject &message)
{
    const auto it = m_peers.constFind(id);
    if (it != m_peers.cend() && it->socket) {
        it->socket->sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
    }
}

void PluginServer::accept()
{
    while (QWebSocket *socket = m_server.nextPendingConnection()) {
        socket->setParent(this);
        socket->setMaxAllowedIncomingMessageSize(MaxMessageSize);
        m_sockets.insert(socket, {});
        connect(socket, &QWebSocket::textMessageReceived, this, [this, socket](const QString &text) {
            handleText(socket, text);
        });
        connect(socket, &QWebSocket::disconnected, this, [this, socket] {
            handleDisconnect(socket);
        });
        QTimer::singleShot(RegistrationTimeout, socket, [this, socket] {
            if (m_sockets.value(socket).isEmpty()) {
                socket->close(QWebSocketProtocol::CloseCodePolicyViolated);
            }
        });
    }
}

void PluginServer::handleText(QWebSocket *socket, const QString &text)
{
    const QJsonObject message = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString id = m_sockets.value(socket);
    if (id.isEmpty()) {
        handleRegistration(socket, message);
    } else if (!message.isEmpty()) {
        Q_EMIT received(id, message);
    } else {
        qCWarning(lcServer) << "Ignoring a message that is not a JSON object from" << id;
    }
}

void PluginServer::handleRegistration(QWebSocket *socket, const QJsonObject &message)
{
    const QString id = message["uuid"_L1].toString();
    const auto it = m_peers.find(id);
    if (it == m_peers.end() || it->socket || message["event"_L1].toString() != it->registerEvent) {
        qCWarning(lcServer) << "Rejecting a connection with an unknown registration";
        socket->close(QWebSocketProtocol::CloseCodePolicyViolated);
        return;
    }
    it->socket = socket;
    m_sockets.insert(socket, id);
    Q_EMIT registered(id);
}

void PluginServer::handleDisconnect(QWebSocket *socket)
{
    const QString id = m_sockets.take(socket);
    socket->deleteLater();
    if (id.isEmpty()) {
        return;
    }
    if (const auto it = m_peers.find(id); it != m_peers.end()) {
        it->socket = nullptr;
    }
    Q_EMIT closed(id);
}
