// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/windowlist.h"

#include "kde/kwinscript.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcWindows, "kachel.windows", QtInfoMsg)

namespace
{
const QString Script = uR"(// Tells Kachel which windows there are. Loaded while its view of them is open.
const timer = new QTimer();
timer.singleShot = true;
timer.interval = 50; // some titles change all the time
timer.timeout.connect(() => {
    const several = workspace.desktops.length > 1;
    const windows = workspace.windowList().filter(window => !window.skipTaskbar && !window.specialWindow && !window.deleted);
    callDBus("%1", "%2", "org.kachel.WindowList", "report", JSON.stringify(windows.map(window => ({
        id: String(window.internalId),
        title: String(window.caption),
        app: String(window.desktopFileName),
        windowClass: String(window.resourceClass),
        desktop: several && window.desktops.length === 1 ? String(window.desktops[0].name) : "",
        active: window === workspace.activeWindow,
        minimized: window.minimized
    }))));
});
function later() {
    if (!timer.active) {
        timer.start();
    }
}
function follow(window) {
    for (const signal of ["captionChanged", "minimizedChanged", "desktopsChanged", "desktopFileNameChanged", "skipTaskbarChanged"]) {
        if (window[signal]) {
            window[signal].connect(later);
        }
    }
    later();
}
workspace.windowList().forEach(follow);
workspace.windowAdded.connect(follow);
workspace.windowRemoved.connect(later);
workspace.windowActivated.connect(later);
workspace.desktopsChanged.connect(later);
later();
)"_s;

/** What KRunner uses to find windows. The number says what to do with the window. */
void run(int action, const QString &id)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.kde.KWin"_s, u"/WindowsRunner"_s, u"org.kde.krunner1"_s, u"Run"_s);
    message.setArguments({u"%1_%2"_s.arg(action).arg(id), QString()});
    QDBusConnection::sessionBus().asyncCall(message);
}
}

WindowList::WindowList(QObject *parent)
    : QObject(parent)
{
}

WindowList::~WindowList() = default;

void WindowList::start()
{
    if (m_script || m_link) {
        return;
    }
    if (m_link = DesktopLink::instance(); m_link) {
        connect(m_link, &DesktopLink::changed, this, &WindowList::readLink);
        readLink();
        return;
    }
    m_script = std::make_unique<KWinScript>(u"org.kachel.windowlist"_s, Script, u"/WindowList"_s, this);
    connect(m_script.get(), &KWinScript::failed, this, [](const QString &message) {
        qCWarning(lcWindows) << "Cannot list the windows:" << message;
    });
    m_script->start();
}

void WindowList::readLink()
{
    m_known = m_link->isConnected();
    m_windows = m_link->windows();
    Q_EMIT changed();
}

void WindowList::stop()
{
    if (m_link) {
        disconnect(m_link, nullptr, this, nullptr);
        m_link = nullptr;
    }
    m_script.reset();
    m_windows.clear();
    m_known = false;
}

const QList<WindowList::Window> &WindowList::windows() const
{
    return m_windows;
}

bool WindowList::isKnown() const
{
    return m_known;
}

void WindowList::activate(const QString &id)
{
    m_link ? m_link->activate(id) : run(0, id);
}

void WindowList::toggleMinimized(const QString &id)
{
    // Only asked for the one in front, which is not minimized
    m_link ? m_link->minimize(id) : run(2, id);
}

void WindowList::report(const QString &windows)
{
    if (calledFromDBus() && !KWinScript::isCaller(*this)) {
        sendErrorReply(QDBusError::AccessDenied);
        return;
    }
    m_windows.clear();
    const QJsonArray list = QJsonDocument::fromJson(windows.toUtf8()).array();
    for (const QJsonValue &one : list) {
        if (one["title"_L1].toString().isEmpty() && one["windowClass"_L1].toString().isEmpty()) {
            continue; // left behind by a window that was closed
        }
        m_windows.append({.id = one["id"_L1].toString(),
                          .title = one["title"_L1].toString(),
                          .app = one["app"_L1].toString(),
                          .windowClass = one["windowClass"_L1].toString(),
                          .desktop = one["desktop"_L1].toString(),
                          .active = one["active"_L1].toBool(),
                          .minimized = one["minimized"_L1].toBool()});
    }
    m_known = true;
    Q_EMIT changed();
}
