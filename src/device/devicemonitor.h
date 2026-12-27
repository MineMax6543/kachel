// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <memory>

struct udev;
struct udev_monitor;

/**
 * Tells when a USB HID device was plugged in and is ready to use. Where nothing reports that, it
 * says so all the time.
 */
class DeviceMonitor : public QObject
{
    Q_OBJECT
public:
    explicit DeviceMonitor(QObject *parent = nullptr);
    ~DeviceMonitor() override;

Q_SIGNALS:
    void hidrawAdded();

private:
    struct Deleter {
        void operator()(udev *context) const;
        void operator()(udev_monitor *monitor) const;
    };
#ifdef KACHEL_LINUX_DESKTOP
    std::unique_ptr<udev, Deleter> m_udev;
    std::unique_ptr<udev_monitor, Deleter> m_monitor;
#endif
};
