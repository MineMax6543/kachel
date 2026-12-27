// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/audiomixer.h"

#include <QMap>
#include <QTimer>

/** The mixer of Windows or macOS. macOS does not tell or change how loud single apps are. */
class SystemMixer : public AudioMixer
{
    Q_OBJECT
public:
    explicit SystemMixer(QObject *parent = nullptr);

    void start() override;
    std::optional<Level> level(const QString &target) const override;
    void setVolume(const QString &target, int percent) override;
    void setMuted(const QString &target, bool muted) override;
    QStringList apps() const override;

private:
    /** What every system does in its own way. */
    static QMap<QString, Level> read();
    static void write(const QString &target, std::optional<int> percent, std::optional<bool> muted);

    void refresh();

    QTimer m_timer;
    QMap<QString, Level> m_levels;
};
