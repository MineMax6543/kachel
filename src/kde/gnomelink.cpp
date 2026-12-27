// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/gnomelink.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace
{
const QString Shell = u"org.gnome.Shell"_s;
const QString Path = u"/org/kachel/Shell"_s;
const QString Interface = u"org.kachel.Shell"_s;

QDBusMessage message(const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage call = QDBusMessage::createMethodCall(Shell, Path, Interface, method);
    call.setArguments(arguments);
    call.setAutoStartService(false);
    return call;
}

QDBusMessage extensions(const QString &method)
{
    QDBusMessage call = QDBusMessage::createMethodCall(Shell, u"/org/gnome/Shell"_s, u"org.gnome.Shell.Extensions"_s, method);
    call.setArguments({GnomeLink::Extension});
    call.setAutoStartService(false);
    return call;
}

void tell(const QString &method, const QVariantList &arguments)
{
    QDBusConnection::sessionBus().asyncCall(message(method, arguments));
}
}

GnomeLink::GnomeLink()
{
    // Sent for every change, and when the extension is turned on or off.
    QDBusConnection::sessionBus().connect(Shell, Path, Interface, u"Changed"_s, this, SLOT(refresh()));
    auto *watcher = new QDBusServiceWatcher(Shell, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &GnomeLink::refresh);
    refresh();
}

bool GnomeLink::isConnected() const
{
    return m_connected;
}

void GnomeLink::refresh()
{
    const int request = ++m_request;
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message(u"Describe"_s)), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, request] {
        call->deleteLater();
        if (request != m_request) {
            return; // asked again since then
        }
        const QDBusPendingReply<QString> reply = *call;
        m_connected = !reply.isError();
        m_windows.clear();
        m_workspaces.clear();
        const QJsonObject answer = m_connected ? QJsonDocument::fromJson(reply.value().toUtf8()).object() : QJsonObject();
        const QJsonArray workspaces = answer["workspaces"_L1].toArray();
        for (const QJsonValue &name : workspaces) {
            m_workspaces.append({QString::number(m_workspaces.size()), name.toString()});
        }
        const QJsonArray windows = answer["windows"_L1].toArray();
        for (const QJsonValue &one : windows) {
            m_windows.append({.id = one["id"_L1].toString(),
                              .title = one["title"_L1].toString(),
                              .app = one["app"_L1].toString().remove(".desktop"_L1),
                              .windowClass = one["windowClass"_L1].toString(),
                              .desktop = m_workspaces.size() > 1 ? m_workspaces.value(one["workspace"_L1].toInt(-1)).name : QString(),
                              .active = one["active"_L1].toBool(),
                              .minimized = one["minimized"_L1].toBool()});
        }
        Q_EMIT changed();
    });
}

QList<DesktopLink::Window> GnomeLink::windows() const
{
    return m_windows;
}

void GnomeLink::activate(const QString &window)
{
    tell(u"Activate"_s, {window});
}

void GnomeLink::minimize(const QString &window)
{
    tell(u"Minimize"_s, {window});
}

QList<DesktopLink::Workspace> GnomeLink::workspaces() const
{
    return m_workspaces;
}

void GnomeLink::switchTo(const QString &workspace)
{
    bool known = false;
    if (const int number = workspace.toInt(&known); known) {
        tell(u"SwitchWorkspace"_s, {number});
    }
}

void GnomeLink::step(int by)
{
    tell(u"StepWorkspace"_s, {by});
}

GnomeLink::State GnomeLink::extensionState()
{
    const QDBusReply<QVariantMap> reply = QDBusConnection::sessionBus().call(extensions(u"GetExtensionInfo"_s), QDBus::Block, 1000);
    // Without an answer or with an empty one, there is no such extension. 1 stands for one that runs.
    if (!reply.isValid() || reply.value().isEmpty()) {
        return State::Unknown;
    }
    return reply.value()[u"state"_s].toInt() == 1 ? State::On : State::Off;
}

void GnomeLink::enableExtension()
{
    QDBusConnection::sessionBus().asyncCall(extensions(u"EnableExtension"_s));
}
