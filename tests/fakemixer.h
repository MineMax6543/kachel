// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/audiomixer.h"

#include <QMap>
#include <QTimer>

/** A sound server that only exists in the test. */
class FakeMixer : public AudioMixer
{
public:
    QMap<QString, Level> levels{{Output, {40, false, {}}}, {Input, {80, false, {}}}, {QStringLiteral("Music"), {100, false, {}}}};
    QStringList names; ///< the apps, known a moment after the start like with a real server
    bool started = false;

    void start() override
    {
        if (!started) {
            started = true;
            QTimer::singleShot(400, this, [this] {
                names = {QStringLiteral("Music")};
                Q_EMIT changed();
            });
        }
    }
    std::optional<Level> level(const QString &target) const override
    {
        return started && levels.contains(target) ? std::optional(levels[target]) : std::nullopt;
    }
    void setVolume(const QString &target, int percent) override
    {
        levels[target].percent = percent;
        Q_EMIT changed();
    }
    void setMuted(const QString &target, bool muted) override
    {
        levels[target].muted = muted;
        Q_EMIT changed();
    }
    QStringList apps() const override
    {
        return names;
    }
};
