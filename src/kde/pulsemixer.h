// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/audiomixer.h"

#include <QHash>
#include <QTimer>

namespace PulseAudioQt
{
class VolumeObject;
}

/** The mixer of the desktop: PipeWire or PulseAudio. */
class PulseMixer : public AudioMixer
{
    Q_OBJECT
public:
    explicit PulseMixer(QObject *parent = nullptr);

    void start() override;
    std::optional<Level> level(const QString &target) const override;
    void setVolume(const QString &target, int percent) override;
    void setMuted(const QString &target, bool muted) override;
    QStringList apps() const override;

private:
    void follow(PulseAudioQt::VolumeObject *object);
    /** An app can play several sounds at once. */
    QList<PulseAudioQt::VolumeObject *> find(const QString &target) const;

    struct App {
        QString name;
        QString icon;
    };
    /** Some apps give their sounds the name of a library. Their process knows better. */
    const App &appOf(const PulseAudioQt::VolumeObject *object) const;

    mutable QHash<QString, App> m_apps; ///< by process and program
    QTimer m_changed; ///< joins changes that come together
    bool m_started = false;
};
