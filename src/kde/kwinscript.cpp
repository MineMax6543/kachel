// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/kwinscript.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
const QString KWin = u"org.kde.KWin"_s;
constexpr int MaxAttempts = 10;

QDBusMessage scripting(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(KWin, u"/Scripting"_s, u"org.kde.kwin.Scripting"_s, method);
    message.setArguments(arguments);
    return message;
}
}

KWinScript::KWinScript(const QString &name, const QString &source, const QString &path, QObject *receiver)
    : m_name(name)
    , m_source(source)
    , m_path(path)
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(1s);
    connect(&m_retry, &QTimer::timeout, this, &KWinScript::load);
    QDBusConnection::sessionBus().registerObject(path, receiver, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableInvokables);
}

KWinScript::~KWinScript()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterObject(m_path);
    bus.call(scripting(u"unloadScript"_s, {m_name}), QDBus::Block, 500);
}

void KWinScript::start()
{
    auto *watcher = new QDBusServiceWatcher(KWin, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        m_attempts = 0;
        load();
    });
    load();
}

bool KWinScript::isCaller(const QDBusContext &context)
{
    return context.connection().interface()->serviceOwner(KWin) == context.message().service();
}

void KWinScript::load()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface()->isServiceRegistered(KWin)) {
        return;
    }
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/kachel"_L1);
    QSaveFile file(folder.filePath(m_name.section(u'.', -1) + ".js"_L1));
    if (!folder.mkpath(u"."_s) || !file.open(QIODevice::WriteOnly)) {
        Q_EMIT failed(file.errorString());
        return;
    }
    file.write(m_source.arg(bus.baseService(), m_path).toUtf8());
    const QString path = file.fileName();
    file.commit();

    // One may be left from a run that crashed. It would report to nobody.
    bus.asyncCall(scripting(u"unloadScript"_s, {m_name}));
    auto *call = new QDBusPendingCallWatcher(bus.asyncCall(scripting(u"loadScript"_s, {path, m_name})), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        const QDBusPendingReply<int> reply = *call;
        if (reply.isError() || reply.value() < 0) {
            // KWin is on the bus a moment before its scripting is.
            if (++m_attempts < MaxAttempts) {
                m_retry.start();
            } else {
                Q_EMIT failed(reply.error().message());
            }
            return;
        }
        const QString object = u"/Scripting/Script%1"_s.arg(reply.value());
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(KWin, object, u"org.kde.kwin.Script"_s, u"run"_s));
    });
}
