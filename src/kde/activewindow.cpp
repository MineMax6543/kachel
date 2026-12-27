// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/activewindow.h"

#include "kde/desktoplink.h"

#include <QDBusConnection>
#include <QGuiApplication>
#include <QLoggingCategory>

#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

Q_LOGGING_CATEGORY(lcWindow, "kachel.window", QtInfoMsg)

namespace
{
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
}

ActiveWindow::ActiveWindow(QObject *parent)
    : QObject(parent)
    , m_script(u"org.kachel.activewindow"_s, Script, u"/ActiveWindow"_s, this)
{
    // Skips windows that are only in front for a moment, as while switching with Alt+Tab.
    m_settle.setSingleShot(true);
    m_settle.setInterval(150ms);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        Q_EMIT changed(m_appId, m_windowClass);
    });
    connect(&m_script, &KWinScript::failed, this, [](const QString &message) {
        qCWarning(lcWindow) << "Profiles cannot follow the active app:" << message;
    });
}

void ActiveWindow::start()
{
    if (const DesktopLink *link = DesktopLink::instance()) {
        const auto read = [this, link] {
            const DesktopLink::Window window = link->active();
            if (link->isConnected() && window.id != std::exchange(m_window, window.id)) {
                activated(window.app, window.windowClass);
            }
        };
        connect(link, &DesktopLink::changed, this, read);
        read();
        return;
    }
    m_script.start();
}

void ActiveWindow::activated(const QString &appId, const QString &windowClass)
{
    if (calledFromDBus() && !KWinScript::isCaller(*this)) {
        sendErrorReply(QDBusError::AccessDenied);
        return;
    }
    qCDebug(lcWindow) << "In front:" << appId << windowClass;
    // The own window is where profiles are edited, so it must not change them. The same goes for
    // file dialogs, which belong to the desktop.
    if (appId == QGuiApplication::desktopFileName() || appId.startsWith("org.freedesktop.impl.portal.desktop."_L1) || windowClass.startsWith("xdg-desktop-portal"_L1, Qt::CaseInsensitive)) {
        m_settle.stop();
        return;
    }
    m_appId = appId;
    m_windowClass = windowClass;
    m_settle.start();
}
