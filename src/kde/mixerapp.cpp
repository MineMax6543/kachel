// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/mixerapp.h"

#include "kde/keyart.h"

#include <KLocalizedString>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr int Step = 5;
const QString LevelColor = u"#3daee9"_s;
const QString MutedColor = u"#da4453"_s;

QString nameOf(const QString &channel)
{
    return channel == AudioMixer::Output ? i18n("Speakers") : channel == AudioMixer::Input ? i18n("Microphone") : channel;
}
}

MixerApp::MixerApp(AudioMixer *mixer, int columns, int rows, QObject *parent)
    : DeckApp(parent)
    , m_mixer(mixer)
    , m_columns(columns)
    , m_rows(rows)
    , m_channels{AudioMixer::Output, AudioMixer::Input}
{
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        m_repeat.setInterval(120ms);
        m_went = true;
        if (!step(m_held, m_step)) {
            m_repeat.stop();
        }
    });
}

void MixerApp::start()
{
    connect(m_mixer, &AudioMixer::changed, this, [this] {
        collect();
        publish();
    });
    m_mixer->start();
    collect();
    publish();
}

void MixerApp::collect()
{
    const QStringList apps = m_mixer->apps();
    for (const QString &app : apps) {
        if (!m_channels.contains(app)) {
            m_channels.append(app);
        }
    }
}

void MixerApp::publish()
{
    Q_EMIT changed(desk());
}

QList<ViewKey> MixerApp::desk() const
{
    // What does not fit follows as further desks, to be scrolled to.
    const int size = m_columns * m_rows;
    QList<ViewKey> keys((m_channels.size() + m_columns - 1) / m_columns * size);
    for (qsizetype i = 0; i < m_channels.size(); ++i) {
        const QString &channel = m_channels[i];
        const auto level = m_mixer->level(channel);
        const auto place = [&](int row, const ViewKey &key) {
            keys[i / m_columns * size + row * m_columns + i % m_columns] = key;
        };
        place(0, tile(u"mute"_s, channel));
        if (!level) {
            continue;
        }
        place(1, button(u"up"_s, channel, u"tabler-plus"_s, i18nc("volume of an app or device", "%1 louder", nameOf(channel))));
        place(2, button(u"down"_s, channel, u"tabler-minus"_s, i18nc("volume of an app or device", "%1 quieter", nameOf(channel))));
        if (m_rows > 3) {
            place(3, button(level->muted ? u"unmute"_s : u"mute"_s, channel, level->muted ? u"tabler-volume-off"_s : u"tabler-volume"_s, level->muted ? i18nc("volume of an app or device", "Unmute %1", nameOf(channel)) : i18nc("volume of an app or device", "Mute %1", nameOf(channel))));
        }
    }
    return keys;
}

ViewKey MixerApp::tile(const QString &action, const QString &channel) const
{
    const auto level = m_mixer->level(channel);
    const bool muted = level && level->muted;
    QString icon;
    if (channel == AudioMixer::Output) {
        icon = muted ? u"tabler-volume-off"_s : u"tabler-volume"_s;
    } else if (channel == AudioMixer::Input) {
        icon = muted ? u"tabler-microphone-off"_s : u"tabler-microphone"_s;
    } else {
        icon = level ? level->icon : QString();
    }
    const QString value = !level ? i18nc("an app that plays nothing, on a key", "Silent") : muted ? i18nc("volume is off", "Muted") : i18nc("percentage", "%1%", level->percent);
    const QString name = level && !level->name.isEmpty() ? level->name : nameOf(channel);
    const QString content = KeyArt::picture(KeyArt::iconData(icon, u"tabler-music"_s), 5, 32) + KeyArt::line(value, 57, 20, true)
        + KeyArt::bar(64, level && !muted ? level->percent / 100.0 : 0, LevelColor) + KeyArt::line(name, 88, 14);
    const QString shown = level ? content : u"<g opacity=\"0.4\">"_s + content + u"</g>"_s;
    return {action + u':' + channel, KeyArt::key(shown, MutedColor, muted ? 0.45 : 0), name + u' ' + value};
}

ViewKey MixerApp::button(const QString &action, const QString &channel, const QString &icon, const QString &name)
{
    const bool muted = action == "unmute"_L1;
    return {action + u':' + channel, KeyArt::key(KeyArt::picture(KeyArt::iconData(icon, icon), 24, 48), MutedColor, muted ? 0.45 : 0), name, action == "up"_L1 || action == "down"_L1};
}

bool MixerApp::step(const QString &channel, int by)
{
    const auto level = m_mixer->level(channel);
    if (!level) {
        return false;
    }
    // Someone who has more than 100 percent wants it, but should not get there by accident.
    const int percent = std::clamp(level->percent + by, 0, std::max(100, level->percent));
    if (by > 0 && level->muted) {
        m_mixer->setMuted(channel, false);
    }
    if (percent == level->percent) {
        return false;
    }
    m_mixer->setVolume(channel, percent);
    return true;
}

void MixerApp::press(const QString &key)
{
    cancel();
    const QString action = key.section(u':', 0, 0);
    const QString channel = key.section(u':', 1);
    if (action == "mute"_L1 || action == "unmute"_L1) {
        if (const auto level = m_mixer->level(channel)) {
            m_mixer->setMuted(channel, !level->muted);
        }
    } else if (action == "up"_L1 || action == "down"_L1) {
        m_held = channel;
        m_step = action == "up"_L1 ? Step : -Step;
        m_repeat.start(450ms);
    }
}

void MixerApp::release()
{
    if (!m_held.isEmpty() && !m_went) {
        step(m_held, m_step);
    }
    cancel();
}

void MixerApp::cancel()
{
    m_repeat.stop();
    m_held.clear();
    m_went = false;
}
