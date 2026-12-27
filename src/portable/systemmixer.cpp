// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/systemmixer.h"

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;

SystemMixer::SystemMixer(QObject *parent)
    : AudioMixer(parent)
{
    // Simpler than following every device and app, which come and go.
    m_timer.setInterval(500ms);
    connect(&m_timer, &QTimer::timeout, this, &SystemMixer::refresh);
}

void SystemMixer::start()
{
    if (!m_timer.isActive()) {
        m_timer.start();
        refresh();
    }
}

std::optional<AudioMixer::Level> SystemMixer::level(const QString &target) const
{
    const auto level = m_levels.find(target);
    return level == m_levels.end() ? std::nullopt : std::optional(*level);
}

void SystemMixer::setVolume(const QString &target, int percent)
{
    write(target, std::clamp(percent, 0, 100), {});
    refresh();
}

void SystemMixer::setMuted(const QString &target, bool muted)
{
    write(target, {}, muted);
    refresh();
}

QStringList SystemMixer::apps() const
{
    QStringList names = m_levels.keys();
    names.removeAll(Output);
    names.removeAll(Input);
    return names;
}

void SystemMixer::refresh()
{
    QMap<QString, Level> levels = read();
    const bool same = std::ranges::equal(levels.asKeyValueRange(), m_levels.asKeyValueRange(), [](const auto &a, const auto &b) {
        return a.first == b.first && a.second.percent == b.second.percent && a.second.muted == b.second.muted;
    });
    if (!same) {
        m_levels = std::move(levels);
        Q_EMIT changed();
    }
}

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
// For trying the portable build on Linux, which has no sound here.
QMap<QString, AudioMixer::Level> SystemMixer::read()
{
    return {};
}

void SystemMixer::write(const QString &, std::optional<int>, std::optional<bool>)
{
}
#endif
