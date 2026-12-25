// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"

#include <QSocketNotifier>

#include <memory>

/** The server that the core runs for plugins, on its own and with signals, to test it. */
class PluginServer : public QObject
{
    Q_OBJECT
public:
    bool listen()
    {
        connect(&m_news, &QSocketNotifier::activated, this, &PluginServer::receive);
        return port() != 0;
    }
    quint16 port() const
    {
        return m_core->port();
    }
    void expect(const QString &id, const QString &registerEvent)
    {
        m_core->expect(Bridge::text(id), Bridge::text(registerEvent));
    }
    void forget(const QString &id)
    {
        m_core->forget(Bridge::text(id));
    }
    bool isRegistered(const QString &id) const
    {
        return m_core->is_registered(Bridge::text(id));
    }
    void send(const QString &id, const QJsonObject &message)
    {
        m_core->send(Bridge::text(id), Bridge::json(message));
    }

Q_SIGNALS:
    void registered(const QString &id);
    void received(const QString &id, const QJsonObject &message);
    void closed(const QString &id);

private:
    void receive()
    {
        for (auto event = m_core->next(); event.taken; event = m_core->next()) {
            const QString id = Bridge::text(event.id);
            switch (event.kind) {
            case core::ServerEventKind::Registered:
                Q_EMIT registered(id);
                break;
            case core::ServerEventKind::Received:
                Q_EMIT received(id, Bridge::json(event.message));
                break;
            case core::ServerEventKind::Closed:
                Q_EMIT closed(id);
                break;
            default:
                break;
            }
        }
    }

    rust::Box<core::Endpoint> m_core = core::new_endpoint();
    QSocketNotifier m_news{m_core->descriptor(), QSocketNotifier::Read};
};
