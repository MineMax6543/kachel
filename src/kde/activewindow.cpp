// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/activewindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcWindow, "kachel.window", QtInfoMsg)

namespace
{
const QString KWin = u"org.kde.KWin"_s;
const QString ScriptName = u"org.kachel.activewindow"_s;
const QString ObjectPath = u"/ActiveWindow"_s;
constexpr int MaxAttempts = 10;

const QString Script = uR"(// Tells Kachel which app is in front. Written and loaded by Kachel, removed when it quits.
function report(window) {
    // Panels, menus and notifications come and go without the user changing the app.
    if (window && !window.desktopWindow && (window.specialWindow || ["plasmashell", "krunner"].includes(String(window.resourceClass)))) {
        return;
    }
    const app = window && !window.desktopWindow;
    callDBus("%1", "%2", "org.kachel.ActiveWindow", "activated", app ? String(window.desktopFileName) : "", app ? String(window.resourceClass) : "");
}
workspace.windowActivated.connect(report);
report(workspace.activeWindow);
)"_s;

QDBusMessage scripting(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(KWin, u"/Scripting"_s, u"org.kde.kwin.Scripting"_s, method);
    message.setArguments(arguments);
    return message;
}
}

ActiveWindow::ActiveWindow(QObject *parent)
    : QObject(parent)
{
    // Skips windows that are only in front for a moment, as while switching with Alt+Tab.
    m_settle.setSingleShot(true);
    m_settle.setInterval(150ms);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        Q_EMIT changed(m_appId, m_windowClass);
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(1s);
    connect(&m_retry, &QTimer::timeout, this, &ActiveWindow::load);
}

ActiveWindow::~ActiveWindow()
{
    QDBusConnection::sessionBus().call(scripting(u"unloadScript"_s, {ScriptName}), QDBus::Block, 500);
}

void ActiveWindow::start()
{
    QDBusConnection::sessionBus().registerObject(ObjectPath, this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableInvokables);
    auto *watcher = new QDBusServiceWatcher(KWin, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        m_attempts = 0;
        load();
    });
    load();
}

void ActiveWindow::load()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface()->isServiceRegistered(KWin)) {
        return;
    }
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/kachel"_L1);
    QSaveFile file(folder.filePath(u"activewindow.js"_s));
    if (!folder.mkpath(u"."_s) || !file.open(QIODevice::WriteOnly)) {
        qCWarning(lcWindow) << "Cannot write the window script:" << file.errorString();
        return;
    }
    file.write(Script.arg(bus.baseService(), ObjectPath).toUtf8());
    const QString path = file.fileName();
    file.commit();

    // One may be left from a run that crashed. It would report to nobody.
    bus.asyncCall(scripting(u"unloadScript"_s, {ScriptName}));
    auto *call = new QDBusPendingCallWatcher(bus.asyncCall(scripting(u"loadScript"_s, {path, ScriptName})), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        const QDBusPendingReply<int> reply = *call;
        if (reply.isError() || reply.value() < 0) {
            // KWin is on the bus a moment before its scripting is.
            if (++m_attempts < MaxAttempts) {
                m_retry.start();
            } else {
                qCWarning(lcWindow) << "Profiles cannot follow the active app:" << reply.error().message();
            }
            return;
        }
        const QString object = u"/Scripting/Script%1"_s.arg(reply.value());
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(KWin, object, u"org.kde.kwin.Script"_s, u"run"_s));
    });
}

void ActiveWindow::activated(const QString &appId, const QString &windowClass)
{
    if (calledFromDBus() && connection().interface()->serviceOwner(KWin) != message().service()) {
        sendErrorReply(QDBusError::AccessDenied);
        return;
    }
    qCDebug(lcWindow) << "In front:" << appId << windowClass;
    // The own window is where profiles are edited, so it must not change them. The same goes for
    // file dialogs, which belong to the desktop.
    if (appId == QGuiApplication::desktopFileName() || appId == "org.freedesktop.impl.portal.desktop.kde"_L1) {
        m_settle.stop();
        return;
    }
    m_appId = appId;
    m_windowClass = windowClass;
    m_settle.start();
}
