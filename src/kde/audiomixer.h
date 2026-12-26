// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>

#include <optional>

/**
 * Volume of the speakers, the microphone and single apps. A target is Output, Input, or the
 * name of an app.
 */
class AudioMixer : public QObject
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Output{"output"};
    static constexpr QLatin1StringView Input{"input"};

    struct Level {
        int percent = 0;
        bool muted = false;
        QString icon; ///< of an app; may be empty
        QString name = {}; ///< what people call the app, if that is not the target; may be empty
    };

    using QObject::QObject;

    /** Connects to the sound server. Until that is done, there are no levels. */
    virtual void start() = 0;
    /** Nothing if there is no such device, or the app is silent. */
    virtual std::optional<Level> level(const QString &target) const = 0;
    virtual void setVolume(const QString &target, int percent) = 0;
    virtual void setMuted(const QString &target, bool muted) = 0;
    /** Names of the apps that use the speakers at the moment. */
    virtual QStringList apps() const = 0;

Q_SIGNALS:
    void changed();
};
