// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/devicemonitor.h"

#include <QSocketNotifier>

#include <libudev.h>

void DeviceMonitor::Deleter::operator()(udev *context) const
{
    udev_unref(context);
}

void DeviceMonitor::Deleter::operator()(udev_monitor *monitor) const
{
    udev_monitor_unref(monitor);
}

DeviceMonitor::DeviceMonitor(QObject *parent)
    : QObject(parent)
    , m_udev(udev_new())
{
    if (!m_udev) {
        return;
    }
    // The "udev" source reports a device only after its access rules were applied.
    m_monitor.reset(udev_monitor_new_from_netlink(m_udev.get(), "udev"));
    if (!m_monitor || udev_monitor_filter_add_match_subsystem_devtype(m_monitor.get(), "hidraw", nullptr) < 0
        || udev_monitor_enable_receiving(m_monitor.get()) < 0) {
        m_monitor.reset();
        return;
    }
    auto *notifier = new QSocketNotifier(udev_monitor_get_fd(m_monitor.get()), QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] {
        if (udev_device *device = udev_monitor_receive_device(m_monitor.get())) {
            const bool added = qstrcmp(udev_device_get_action(device), "add") == 0;
            udev_device_unref(device);
            if (added) {
                Q_EMIT hidrawAdded();
            }
        }
    });
}

DeviceMonitor::~DeviceMonitor() = default;
