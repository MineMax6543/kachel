// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/desktoplink.h"

#include "kde/gnomelink.h"
#ifdef KACHEL_LINUX_DESKTOP
#include "kde/x11link.h"
#endif

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPointer>

#include <algorithm>

using namespace Qt::StringLiterals;

bool DesktopLink::isX11()
{
    return QGuiApplication::platformName() == "xcb"_L1 && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}

bool DesktopLink::isGnome()
{
    // A list such as “ubuntu:GNOME”
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':').contains("GNOME"_L1, Qt::CaseInsensitive);
}

DesktopLink *DesktopLink::instance()
{
    static QPointer<DesktopLink> link;
    static bool known = false;
    if (!known) {
        known = true;
#ifdef KACHEL_LINUX_DESKTOP
        if (isX11()) {
            if (auto x11 = std::make_unique<X11Link>(); x11->isConnected() && !x11->isKWin()) {
                link = x11.release();
            }
        } else if (isGnome()) {
            link = new GnomeLink;
        }
#endif
        if (link) {
            link->setParent(qApp);
        }
    }
    return link;
}

DesktopLink::Window DesktopLink::active() const
{
    const QList<Window> all = windows();
    const auto window = std::ranges::find(all, true, &Window::active);
    return window == all.end() ? Window() : *window;
}
