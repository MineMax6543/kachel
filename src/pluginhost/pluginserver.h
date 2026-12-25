// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QWebSocketServer>

class QWebSocket;

/**
 * The WebSocket endpoint that plugins and their settings pages connect to.
 *
 * Any local program or web page can reach a loopback port, so a connection is only accepted
 * after it registers with an ID handed out by expect().
 */
class PluginServer : public QObject
{
    Q_OBJECT
public:
    explicit PluginServer(QObject *parent = nullptr);
    ~PluginServer() override;

    bool listen();
    quint16 port() const;

    /** Allows one peer to register as @p id. */
    void expect(const QString &id, const QString &registerEvent);
    /** Closes the peer's connection and forgets the ID. */
    void forget(const QString &id);
    bool isRegistered(const QString &id) const;
    /** Does nothing if the peer is not connected. */
    void send(const QString &id, const QJsonObject &message);

Q_SIGNALS:
    void registered(const QString &id);
    void received(const QString &id, const QJsonObject &message);
    void closed(const QString &id);

private:
    struct Peer {
        QString registerEvent;
        QWebSocket *socket = nullptr;
    };

    void accept();
    void handleText(QWebSocket *socket, const QString &text);
    void handleRegistration(QWebSocket *socket, const QJsonObject &message);
    void handleDisconnect(QWebSocket *socket);

    QWebSocketServer m_server;
    QHash<QString, Peer> m_peers;
    QHash<QWebSocket *, QString> m_sockets; ///< empty ID until registered
};
