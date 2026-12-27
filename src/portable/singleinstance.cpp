// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/singleinstance.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QLocalSocket>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace
{
constexpr int Timeout = 3000;
constexpr qint64 MaxSize = 1024 * 1024;

QString lockFile()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + "/kachel"_L1;
    QDir().mkpath(folder);
    return folder + "/running.lock"_L1;
}

/** Everybody on the computer sees these names, so each user needs one of their own. */
QString serverName()
{
    return "kachel-"_L1 + QString::fromLatin1(QCryptographicHash::hash(lockFile().toUtf8(), QCryptographicHash::Sha256).toHex().first(16));
}
}

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
    , m_lock(lockFile())
{
    m_lock.setStaleLockTime(0); // only the end of the program counts, not the time
    m_first = m_lock.tryLock();
    if (m_first) {
        connect(&m_server, &QLocalServer::newConnection, this, &SingleInstance::receive);
        m_server.setSocketOptions(QLocalServer::UserAccessOption);
        QLocalServer::removeServer(serverName()); // left behind by a crash
        m_server.listen(serverName());
        return;
    }
    QLocalSocket socket;
    socket.connectToServer(serverName());
    if (socket.waitForConnected(Timeout)) {
        QDataStream stream(&socket);
        stream << QCoreApplication::arguments() << QDir::currentPath();
        socket.waitForBytesWritten(Timeout);
        socket.disconnectFromServer();
        if (socket.state() != QLocalSocket::UnconnectedState) {
            socket.waitForDisconnected(Timeout);
        }
    }
}

bool SingleInstance::isFirst() const
{
    return m_first;
}

void SingleInstance::receive()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        socket->setReadBufferSize(MaxSize);
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
            QStringList arguments;
            QString folder;
            QDataStream stream(socket);
            stream >> arguments >> folder;
            if (stream.status() == QDataStream::Ok && !arguments.isEmpty()) {
                Q_EMIT activateRequested(arguments, folder);
            }
            socket->deleteLater();
        });
        if (socket->state() == QLocalSocket::UnconnectedState) {
            Q_EMIT socket->disconnected();
        }
    }
}
