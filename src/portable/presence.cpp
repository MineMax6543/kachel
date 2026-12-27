// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/presence.h"

#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace
{
constexpr qint64 AwayAfter = 10'000;
/** Nothing else keeps a timer waiting that long. */
constexpr auto Asleep = 15s;
}

Presence::Presence(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(250ms); // asking takes next to no time
    connect(&m_timer, &QTimer::timeout, this, &Presence::look);
}

void Presence::start()
{
    m_timer.start();
}

void Presence::look()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (const QDateTime last = std::exchange(m_last, now); last.isValid() && now - last > Asleep) {
        Q_EMIT wokeUp();
    }
    // Counts from the second look on: while switching, others are in front for a moment.
    if (const std::optional<QString> app = appInFront(); app && std::exchange(m_candidate, *app) == *app && *app != m_app) {
        m_app = *app;
        Q_EMIT appChanged(m_app);
    }
    if (const bool away = idleMilliseconds() >= AwayAfter; away != std::exchange(m_away, away)) {
        Q_EMIT awayChanged(away);
    }
    if (const bool locked = isLocked(); locked != std::exchange(m_locked, locked)) {
        Q_EMIT lockedChanged(locked);
    }
}

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
// For trying the portable build on Linux, which cannot tell.
std::optional<QString> Presence::appInFront()
{
    return {};
}

qint64 Presence::idleMilliseconds()
{
    return 0;
}

bool Presence::isLocked()
{
    return false;
}
#endif
