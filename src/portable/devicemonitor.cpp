// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/devicemonitor.h"

#include <QTimer>

#include <chrono>

using namespace std::chrono_literals;

DeviceMonitor::DeviceMonitor(QObject *parent)
    : QObject(parent)
{
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &DeviceMonitor::hidrawAdded);
    timer->start(3s);
}

DeviceMonitor::~DeviceMonitor() = default;
