// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/idlewatch.h"

#include "qwayland-ext-idle-notify-v1.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QWaylandClientExtension>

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

IdleWatch::IdleWatch(QObject *parent)
    : QObject(parent)
{
}

IdleWatch::~IdleWatch() = default;

void IdleWatch::start()
{
    if (QGuiApplication::platformName().startsWith("wayland"_L1)) {
        m_notifier = std::make_unique<IdleNotifier>([this](bool away) {
            Q_EMIT awayChanged(away);
        });
    }
    watchLocker();
}

void IdleWatch::watchLocker()
{
    const QString service = u"org.freedesktop.ScreenSaver"_s;
    const QString path = u"/ScreenSaver"_s;
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, service, u"ActiveChanged"_s, this, SIGNAL(lockedChanged(bool)));
    // The app may be started while the screen is locked already.
    auto *call = new QDBusPendingCallWatcher(bus.asyncCall(QDBusMessage::createMethodCall(service, path, service, u"GetActive"_s)), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        if (const QDBusPendingReply<bool> locked = *call; !locked.isError() && locked.value()) {
            Q_EMIT lockedChanged(true);
        }
    });
}
