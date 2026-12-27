// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/idlewatch.h"

#include "kde/desktoplink.h"
#include "qwayland-ext-idle-notify-v1.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QGuiApplication>
#include <QTimer>
#include <QWaylandClientExtension>

#include <xcb/screensaver.h>

#include <cstdlib>
#include <functional>

using namespace Qt::StringLiterals;

namespace
{
constexpr uint AwayAfter = 10000; // ms

class IdleNotification : public QtWayland::ext_idle_notification_v1
{
public:
    IdleNotification(struct ::ext_idle_notification_v1 *object, std::function<void(bool)> report)
        : QtWayland::ext_idle_notification_v1(object)
        , m_report(std::move(report))
    {
    }
    ~IdleNotification() override
    {
        destroy();
    }

protected:
    void ext_idle_notification_v1_idled() override
    {
        m_report(true);
    }
    void ext_idle_notification_v1_resumed() override
    {
        m_report(false);
    }

private:
    const std::function<void(bool)> m_report;
};
}

/**
 * Asks the compositor directly. KIdleTime would be simpler, but it never reports anything while a
 * window keeps the monitor on, and many do so for hours.
 */
class IdleNotifier : public QWaylandClientExtensionTemplate<IdleNotifier>, public QtWayland::ext_idle_notifier_v1
{
    static constexpr int InputOnly = 2; // the version that can ignore such windows
public:
    explicit IdleNotifier(const std::function<void(bool)> &report)
        : QWaylandClientExtensionTemplate(InputOnly)
    {
        // Also when the compositor has come back after a crash.
        const auto update = [this, report] {
            m_notification.reset();
            report(false);
            if (!isActive() && isInitialized()) {
                destroy();
            }
            const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
            wl_seat *seat = isActive() && wayland ? wayland->seat() : nullptr;
            if (seat) {
                auto *notification = QWaylandClientExtension::version() >= InputOnly ? get_input_idle_notification(AwayAfter, seat) : get_idle_notification(AwayAfter, seat);
                m_notification = std::make_unique<IdleNotification>(notification, report);
            }
        };
        connect(this, &QWaylandClientExtension::activeChanged, this, update);
        initialize();
    }
    ~IdleNotifier() override
    {
        m_notification.reset();
        if (isInitialized()) {
            destroy();
        }
    }

private:
    std::unique_ptr<IdleNotification> m_notification;
};

/** The same on X11, which has to be asked again and again. */
class IdleTimer : public QTimer
{
public:
    explicit IdleTimer(std::function<void(bool)> report)
        : m_connection(xcb_connect(nullptr, nullptr))
        , m_report(std::move(report))
    {
        setInterval(2000);
        setTimerType(Qt::VeryCoarseTimer);
        connect(this, &QTimer::timeout, this, &IdleTimer::look);
        if (!xcb_connection_has_error(m_connection)) {
            start();
        }
    }
    ~IdleTimer() override
    {
        xcb_disconnect(m_connection);
    }

private:
    void look()
    {
        const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(m_connection)).data->root;
        xcb_screensaver_query_info_reply_t *info = xcb_screensaver_query_info_reply(m_connection, xcb_screensaver_query_info(m_connection, root), nullptr);
        if (!info) {
            stop();
            return;
        }
        const bool away = info->ms_since_user_input >= AwayAfter;
        std::free(info);
        // Quicker while somebody is away, as they expect the keys at once when they are back.
        setInterval(away ? 300 : 2000);
        if (away != std::exchange(m_away, away)) {
            m_report(away);
        }
    }

    xcb_connection_t *const m_connection;
    const std::function<void(bool)> m_report;
    bool m_away = false;
};

IdleWatch::IdleWatch(QObject *parent)
    : QObject(parent)
{
}

IdleWatch::~IdleWatch() = default;

void IdleWatch::start()
{
    if (DesktopLink::isX11()) {
        m_timer = std::make_unique<IdleTimer>([this](bool away) {
            Q_EMIT awayChanged(away);
        });
    } else if (DesktopLink::isGnome()) {
        watchGnome();
    } else if (QGuiApplication::platformName().startsWith("wayland"_L1)) {
        m_notifier = std::make_unique<IdleNotifier>([this](bool away) {
            Q_EMIT awayChanged(away);
        });
    }
    watchLocker();
}

namespace
{
const QString Mutter = u"org.gnome.Mutter.IdleMonitor"_s;
const QString MutterPath = u"/org/gnome/Mutter/IdleMonitor/Core"_s;
}

void IdleWatch::watchGnome()
{
    QDBusConnection::sessionBus().connect(Mutter, MutterPath, Mutter, u"WatchFired"_s, this, SLOT(watchFired(uint)));
    auto *watcher = new QDBusServiceWatcher(Mutter, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForRegistration, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, [this] {
        Q_EMIT awayChanged(false);
        askGnome(true);
    });
    askGnome(true);
}

void IdleWatch::askGnome(bool away)
{
    QDBusMessage message = QDBusMessage::createMethodCall(Mutter, MutterPath, Mutter, away ? u"AddIdleWatch"_s : u"AddUserActiveWatch"_s);
    if (away) {
        message << qulonglong(AwayAfter);
    }
    message.setAutoStartService(false);
    auto *call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, away] {
        call->deleteLater();
        if (const QDBusPendingReply<uint> id = *call; !id.isError()) {
            (away ? m_awayWatch : m_backWatch) = id.value();
        }
    });
}

void IdleWatch::watchFired(uint id)
{
    // That for being away stays, that for coming back is only good for once.
    if (id != 0 && id == m_awayWatch) {
        askGnome(false);
        Q_EMIT awayChanged(true);
    } else if (id != 0 && id == m_backWatch) {
        m_backWatch = 0;
        Q_EMIT awayChanged(false);
    }
}

void IdleWatch::watchLocker()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const std::pair<QString, QString> lockers[] = {
        {u"org.freedesktop.ScreenSaver"_s, u"/ScreenSaver"_s},
        {u"org.gnome.ScreenSaver"_s, u"/org/gnome/ScreenSaver"_s},
        {u"org.cinnamon.ScreenSaver"_s, u"/org/cinnamon/ScreenSaver"_s},
        {u"org.mate.ScreenSaver"_s, u"/org/mate/ScreenSaver"_s},
        {u"org.xfce.ScreenSaver"_s, u"/org/xfce/ScreenSaver"_s},
    };
    for (const auto &[service, path] : lockers) {
        bus.connect(service, path, service, u"ActiveChanged"_s, this, SLOT(lockChanged(bool)));
        // The app may be started while the screen is locked already.
        QDBusMessage message = QDBusMessage::createMethodCall(service, path, service, u"GetActive"_s);
        message.setAutoStartService(false); // some of them would lock the screen from then on
        auto *call = new QDBusPendingCallWatcher(bus.asyncCall(message), this);
        connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, path] {
            call->deleteLater();
            if (const QDBusPendingReply<bool> locked = *call; !locked.isError() && locked.value()) {
                setLocked(path, true);
            }
        });
    }
}

void IdleWatch::lockChanged(bool locked)
{
    setLocked(message().path(), locked);
}

void IdleWatch::setLocked(const QString &locker, bool locked)
{
    // Some answer to several of the names.
    const bool before = !m_lockers.isEmpty();
    locked ? void(m_lockers.insert(locker)) : void(m_lockers.remove(locker));
    if (before == m_lockers.isEmpty()) {
        Q_EMIT lockedChanged(locked);
    }
}
