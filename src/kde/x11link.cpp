// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/x11link.h"

#include <QSocketNotifier>

#include <xcb/xcb.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr uint OnAllDesktops = 0xffffffff;
constexpr uint Pager = 2; ///< for the window manager, what a taskbar asks for is what the user wants

template<typename T>
struct Free {
    void operator()(T *pointer) const
    {
        std::free(pointer);
    }
};
template<typename T>
using Reply = std::unique_ptr<T, Free<T>>;
}

X11Link::X11Link()
{
    int screen = 0;
    m_connection = xcb_connect(nullptr, &screen);
    if (xcb_connection_has_error(m_connection)) {
        return;
    }
    auto roots = xcb_setup_roots_iterator(xcb_get_setup(m_connection));
    for (; screen > 0 && roots.rem > 1; --screen) {
        xcb_screen_next(&roots);
    }
    m_root = roots.data->root;
    const uint events = XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(m_connection, m_root, XCB_CW_EVENT_MASK, &events);

    m_read.setSingleShot(true);
    m_read.setInterval(50ms); // some titles change all the time
    connect(&m_read, &QTimer::timeout, this, &X11Link::read);
    auto *notifier = new QSocketNotifier(xcb_get_file_descriptor(m_connection), QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, notifier] {
        handleEvents();
        notifier->setEnabled(isConnected());
    });
    for (const char *name : {"_NET_ACTIVE_WINDOW", "WM_CHANGE_STATE", "_NET_CURRENT_DESKTOP"}) {
        atom(name);
    }
    read();
}

X11Link::~X11Link()
{
    xcb_disconnect(m_connection);
}

bool X11Link::isConnected() const
{
    return !xcb_connection_has_error(m_connection);
}

bool X11Link::isKWin() const
{
    const QList<uint> manager = numbers(m_root, "_NET_SUPPORTING_WM_CHECK");
    return !manager.isEmpty() && text(manager.first(), "_NET_WM_NAME") == "KWin"_L1;
}

uint X11Link::atom(const char *name) const
{
    uint &atom = m_atoms[name];
    if (atom == 0) {
        const Reply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(m_connection, xcb_intern_atom(m_connection, false, uint16_t(qstrlen(name)), name), nullptr));
        atom = reply ? reply->atom : 0;
    }
    return atom;
}

QByteArray X11Link::property(uint window, const char *name, uint length) const
{
    const auto cookie = xcb_get_property(m_connection, false, window, atom(name), XCB_GET_PROPERTY_TYPE_ANY, 0, length);
    const Reply<xcb_get_property_reply_t> reply(xcb_get_property_reply(m_connection, cookie, nullptr));
    return reply ? QByteArray(static_cast<const char *>(xcb_get_property_value(reply.get())), xcb_get_property_value_length(reply.get())) : QByteArray();
}

QList<uint> X11Link::numbers(uint window, const char *name) const
{
    const QByteArray data = property(window, name, 16 * 1024);
    QList<uint> numbers(data.size() / 4);
    std::memcpy(numbers.data(), data.constData(), size_t(numbers.size()) * 4);
    return numbers;
}

QString X11Link::text(uint window, const char *name) const
{
    return QString::fromUtf8(property(window, name));
}

void X11Link::ask(uint window, const char *what, const QList<uint> &data)
{
    xcb_client_message_event_t event{};
    event.response_type = XCB_CLIENT_MESSAGE;
    event.format = 32;
    event.window = window;
    event.type = atom(what);
    std::ranges::copy(data, event.data.data32);
    xcb_send_event(m_connection, false, m_root, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT, reinterpret_cast<const char *>(&event));
    xcb_flush(m_connection);
}

void X11Link::handleEvents()
{
    while (const Reply<xcb_generic_event_t> event{xcb_poll_for_event(m_connection)}) {
        if ((event->response_type & 0x7f) == XCB_PROPERTY_NOTIFY && !m_read.isActive()) {
            m_read.start();
        }
    }
}

void X11Link::read()
{
    const QList<uint> all = numbers(m_root, "_NET_CLIENT_LIST");
    const uint active = numbers(m_root, "_NET_ACTIVE_WINDOW").value(0);
    m_workspace = int(numbers(m_root, "_NET_CURRENT_DESKTOP").value(0));
    const uint count = std::min(numbers(m_root, "_NET_NUMBER_OF_DESKTOPS").value(0), 100U);
    const QStringList names = text(m_root, "_NET_DESKTOP_NAMES").split(QChar(u'\0'));
    m_workspaces.clear();
    m_places.clear();
    for (uint i = 0; i < count; ++i) {
        const QString name = names.value(i);
        m_workspaces.append({QString::number(i), name.isEmpty() ? QString::number(i + 1) : name});
    }
    QList<Window> windows;
    for (const uint id : all) {
        if (!m_watched.contains(id)) {
            const uint events = XCB_EVENT_MASK_PROPERTY_CHANGE;
            xcb_change_window_attributes(m_connection, id, XCB_CW_EVENT_MASK, &events);
        }
        const QList<uint> states = numbers(id, "_NET_WM_STATE");
        const QList<uint> types = numbers(id, "_NET_WM_WINDOW_TYPE");
        // The first one counts, but some apps begin with one of their own.
        const auto type = std::ranges::find_if(types, [this](uint one) {
            return one == atom("_NET_WM_WINDOW_TYPE_NORMAL") || one == atom("_NET_WM_WINDOW_TYPE_DIALOG") || one == atom("_NET_WM_WINDOW_TYPE_UTILITY");
        });
        const bool usual = types.isEmpty() || (type != types.end() && *type != atom("_NET_WM_WINDOW_TYPE_UTILITY"));
        if (!usual || states.contains(atom("_NET_WM_STATE_SKIP_TASKBAR"))) {
            continue;
        }
        Window window{.id = QString::number(id), .title = text(id, "_NET_WM_NAME")};
        if (window.title.isEmpty()) {
            window.title = QString::fromLocal8Bit(property(id, "WM_NAME"));
        }
        // Name and class, both with a zero at the end
        window.windowClass = QString::fromLocal8Bit(property(id, "WM_CLASS").split('\0').value(1));
        for (const char *name : {"_KDE_NET_WM_DESKTOP_FILE", "_GTK_APPLICATION_ID"}) {
            if (window.app.isEmpty()) {
                window.app = text(id, name);
            }
        }
        const QList<uint> desktop = numbers(id, "_NET_WM_DESKTOP");
        if (m_workspaces.size() > 1 && !desktop.isEmpty() && desktop.first() != OnAllDesktops) {
            m_places.insert(window.id, desktop.first());
            window.desktop = m_workspaces.value(desktop.first()).name;
        }
        window.active = id == active;
        window.minimized = states.contains(atom("_NET_WM_STATE_HIDDEN"));
        windows.append(window);
    }
    m_watched = all;
    m_windows = windows;
    xcb_flush(m_connection);
    Q_EMIT changed();
    // Events that came along with the answers above do not wake the socket again.
    handleEvents();
}

QList<DesktopLink::Window> X11Link::windows() const
{
    return m_windows;
}

void X11Link::activate(const QString &window)
{
    // Not all window managers do this by themselves.
    if (const uint place = m_places.value(window, uint(m_workspace)); place != uint(m_workspace)) {
        switchTo(QString::number(place));
    }
    ask(window.toUInt(), "_NET_ACTIVE_WINDOW", {Pager, XCB_CURRENT_TIME});
}

void X11Link::minimize(const QString &window)
{
    constexpr uint Iconic = 3;
    ask(window.toUInt(), "WM_CHANGE_STATE", {Iconic});
}

QList<DesktopLink::Workspace> X11Link::workspaces() const
{
    return m_workspaces;
}

void X11Link::switchTo(const QString &workspace)
{
    bool known = false;
    if (const uint number = workspace.toUInt(&known); known) {
        ask(m_root, "_NET_CURRENT_DESKTOP", {number, XCB_CURRENT_TIME});
    }
}

void X11Link::step(int by)
{
    if (const int count = int(m_workspaces.size()); count > 1) {
        // Remembered at once, for somebody who presses quickly
        m_workspace = ((m_workspace + by) % count + count) % count;
        switchTo(QString::number(m_workspace));
    }
}
