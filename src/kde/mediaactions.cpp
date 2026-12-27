// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/mediaactions.h"

#include "kde/audiomixer.h"
#include "kde/mixerapp.h"

#include <KLocalizedString>

#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <algorithm>
#include <utility>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr qint64 MaxCoverSize = 8 * 1024 * 1024;

ActionDefinition define(QLatin1StringView uuid, const QString &name, const QString &icon, const QString &tooltip)
{
    ActionDefinition action;
    action.uuid = uuid;
    action.name = name;
    action.icon = "icon:"_L1 + icon;
    action.tooltip = tooltip;
    action.states = {StateDefinition{.image = action.icon}};
    return action;
}

QString targetOf(const QJsonObject &settings)
{
    return settings["target"_L1].toString(AudioMixer::Output);
}
}

MediaActions::MediaActions(AudioMixer *mixer, QObject *parent)
    : ActionBackend(parent)
    , m_mixer(mixer)
{
    connect(mixer, &AudioMixer::changed, this, qOverload<>(&MediaActions::refresh));
    connect(&m_players, &MediaPlayers::changed, this, qOverload<>(&MediaActions::refresh));
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        m_repeat.setInterval(120ms);
        m_went = true;
        changeVolume(m_repeated);
    });
}

MediaActions::~MediaActions() = default;

QString MediaActions::id() const
{
    return u"kachel.media"_s;
}

QString MediaActions::category() const
{
    return i18nc("category of actions", "Media and Sound");
}

QString MediaActions::categoryIcon() const
{
    return u"icon:tabler-volume"_s;
}

QList<ActionDefinition> MediaActions::actions() const
{
    ActionDefinition playing = define(NowPlaying, i18n("Now Playing"), u"tabler-music"_s, i18n("Shows the cover and title of what is playing. Press to play or pause."));
    playing.supportsDials = true;
    playing.dialLayout = u"$A1"_s;
    playing.dialHints = {i18nc("what turning a dial does", "Next or previous title"), i18nc("what pressing a dial does", "Play or pause"), i18nc("what touching the strip above a dial does", "Play or pause")};
#ifndef KACHEL_LINUX_DESKTOP
    playing.visible = false; // the media keys work, but nobody tells what is playing
#endif
    ActionDefinition volume = define(Volume, i18n("Volume"), u"tabler-volume"_s, i18n("Changes or mutes the speakers, the microphone or a single app"));
    volume.supportsDials = true;
    volume.actsOnPress = true;
    volume.dialLayout = u"$B1"_s;
    volume.dialHints = {i18nc("what turning a dial does", "Change the volume"), i18nc("what pressing a dial does", "Mute or unmute"), i18nc("what touching the strip above a dial does", "Mute or unmute")};
    ActionDefinition mixer = define(Mixer, i18n("Mixer"), u"tabler-adjustments"_s, i18n("Shows the speakers, the microphone and all apps that play something, to change and mute their volume"));
    mixer.opensView = true;
    return {
        define(Media, i18n("Media Control"), u"tabler-player-play"_s, i18n("Plays, pauses or skips what the current player plays")),
        playing,
        volume,
        mixer,
    };
}

QUrl MediaActions::settingsComponent(const QString &action) const
{
    if (action == Mixer) {
        return {};
    }
    const QString name = action == Media ? u"Media"_s : action == NowPlaying ? u"NowPlaying"_s : u"Volume"_s;
    return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/%1Settings.qml"_s.arg(name));
}

void MediaActions::appear(const ActionEvent &event)
{
    if (event.action == Mixer) {
        return;
    }
    // Not before they are needed.
    event.action == Volume ? m_mixer->start() : m_players.start();
    refresh(event.context, m_keys[event.context] = {.action = event.action, .settings = event.settings, .isDial = event.isDial});
}

void MediaActions::settingsEdited(const ActionEvent &event)
{
    if (const auto key = m_keys.find(event.context); key != m_keys.end()) {
        key->settings = event.settings;
        refresh(event.context, *key);
    }
}

void MediaActions::disappear(const ActionEvent &event)
{
    m_keys.remove(event.context);
    m_repeat.stop();
}

void MediaActions::refresh()
{
    for (auto key = m_keys.begin(); key != m_keys.end(); ++key) {
        refresh(key.key(), *key);
    }
}

void MediaActions::refresh(const QString &context, Key &key)
{
    QString image;
    QString title;
    QJsonObject strip;
    const QString command = key.settings["command"_L1].toString();
    if (key.action == Volume) {
        const QString target = targetOf(key.settings);
        const auto level = m_mixer->level(target);
        const bool muted = level && level->muted;
        title = !level ? u"–"_s : muted ? i18nc("volume is off", "Muted") : i18nc("percentage", "%1%", level->percent);
        if (target == AudioMixer::Input) {
            image = muted ? u"icon:tabler-microphone-off"_s : u"icon:tabler-microphone"_s;
        } else if (target != AudioMixer::Output && level && !level->icon.isEmpty()) {
            image = "icon:"_L1 + level->icon;
        } else {
            image = muted ? u"icon:tabler-volume-off"_s : command == "down"_L1 && !key.isDial ? u"icon:tabler-volume-2"_s : u"icon:tabler-volume"_s;
        }
        const QString name = target == AudioMixer::Output ? i18n("Speakers") : target == AudioMixer::Input ? i18n("Microphone") : target;
        strip = {{u"title"_s, name}, {u"value"_s, title}, {u"indicator"_s, level && !muted ? level->percent : 0}, {u"icon"_s, image}};
    } else {
        const auto track = m_players.current();
        if (key.action == NowPlaying) {
            if (track) {
                loadCover(track->cover);
                image = track->cover == m_coverUrl ? m_cover : QString();
                title = key.settings["showTitle"_L1].toBool(true) ? track->title : QString();
            }
            strip = {{u"title"_s, track ? track->title : i18n("Nothing is playing")}, {u"value"_s, !track ? QString() : track->playing ? u"▶"_s : u"⏸"_s}, {u"icon"_s, image}};
        } else if (command == "next"_L1) {
            image = u"icon:tabler-player-skip-forward"_s;
        } else if (command == "previous"_L1) {
            image = u"icon:tabler-player-skip-back"_s;
        } else if (command == "stop"_L1) {
            image = u"icon:tabler-player-stop"_s;
        } else {
            image = track && track->playing ? u"icon:tabler-player-pause"_s : u"icon:tabler-player-play"_s;
        }
    }
    if (key.isDial) {
        if (strip != key.strip) {
            key.strip = strip;
            Q_EMIT stripRequested(context, strip);
        }
        return;
    }
    if (image != key.image) {
        key.image = image;
        Q_EMIT imageRequested(context, image, -1);
    }
    if (title != key.title) {
        key.title = title;
        Q_EMIT titleRequested(context, title, -1);
    }
}

void MediaActions::loadCover(const QUrl &url)
{
    if (url == m_coverUrl) {
        return;
    }
    m_coverUrl = url;
    m_cover.clear();
    if (url.isLocalFile()) {
        m_cover = url.toLocalFile();
    } else if (url.scheme() == "data"_L1) {
        m_cover = url.toString();
    } else if (url.scheme() == "http"_L1 || url.scheme() == "https"_L1) {
        if (!m_network) {
            m_network = std::make_unique<QNetworkAccessManager>();
        }
        QNetworkRequest request(url);
        request.setTransferTimeout(10s);
        QNetworkReply *reply = m_network->get(request);
        connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
            if (received > MaxCoverSize) {
                reply->abort();
            }
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError && url == m_coverUrl) {
                const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString().section(u';', 0, 0);
                m_cover = "data:"_L1 + type + ";base64,"_L1 + QString::fromLatin1(reply->readAll().toBase64());
                refresh();
            }
        });
    }
}

bool MediaActions::changeVolume(const QJsonObject &settings)
{
    const QString target = targetOf(settings);
    const auto level = m_mixer->level(target);
    if (!level) {
        return false;
    }
    const QString command = settings["command"_L1].toString(u"up"_s);
    if (command == "mute"_L1) {
        m_mixer->setMuted(target, !level->muted);
        return true;
    }
    int percent = settings["value"_L1].toInt(command == "set"_L1 ? 50 : 5);
    if (command == "up"_L1) {
        // Someone who has more than 100 percent wants it, but should not get there by accident.
        percent = std::min(level->percent + percent, std::max(100, level->percent));
    } else if (command == "down"_L1) {
        percent = level->percent - percent;
    }
    m_mixer->setVolume(target, std::clamp(percent, 0, 150));
    if (level->muted && command != "down"_L1) {
        m_mixer->setMuted(target, false);
    }
    return true;
}

void MediaActions::viewKeyDown(const QString &context, const QString &key)
{
    m_apps.press(context, key);
}

void MediaActions::viewKeyUp(const QString &context)
{
    m_apps.release(context);
}

bool MediaActions::viewBack(const QString &context)
{
    return m_apps.back(context);
}

void MediaActions::viewClosed(const QString &context)
{
    m_apps.close(context);
}

void MediaActions::keyDown(const ActionEvent &event)
{
    if (event.action == Mixer) {
        m_apps.open<MixerApp>(event, m_mixer, event.deck ? event.deck->viewColumns() : 7, event.deck ? event.deck->viewRows() : 4);
        return;
    }
    bool ok = false;
    const QString command = event.settings["command"_L1].toString();
    if (event.action == Volume && event.isDial) {
        QJsonObject mute = event.settings;
        mute["command"_L1] = u"mute"_s;
        ok = changeVolume(mute);
    } else if (event.action == Volume) {
        // The first change comes with the release, unless the key is held.
        m_went = false;
        m_repeat.stop();
        if (command.isEmpty() || command == "up"_L1 || command == "down"_L1) {
            m_repeated = event.settings;
            m_repeat.start(450ms);
        }
        return;
    } else if (event.action == NowPlaying) {
        ok = m_players.send(u"PlayPause"_s);
    } else {
        static const QHash<QString, QString> methods{{u"next"_s, u"Next"_s}, {u"previous"_s, u"Previous"_s}, {u"stop"_s, u"Stop"_s}};
        ok = m_players.send(methods.value(command, u"PlayPause"_s));
    }
    if (!ok) {
        Q_EMIT feedbackRequested(event.context, false);
    }
}

void MediaActions::dialTurned(const ActionEvent &event, int ticks, bool pressed)
{
    Q_UNUSED(pressed)
    if (event.action == NowPlaying) {
        m_players.send(ticks > 0 ? u"Next"_s : u"Previous"_s);
        return;
    }
    QJsonObject change = event.settings;
    change["command"_L1] = ticks > 0 ? u"up"_s : u"down"_s;
    const int step = std::clamp(event.settings["step"_L1].toInt(2), 1, 20);
    change["value"_L1] = step * std::abs(ticks);
    if (!changeVolume(change)) {
        Q_EMIT feedbackRequested(event.context, false);
    }
}

void MediaActions::dialTouched(const ActionEvent &event, bool hold, QPoint position)
{
    Q_UNUSED(hold)
    Q_UNUSED(position)
    keyDown(event);
}

void MediaActions::keyUp(const ActionEvent &event)
{
    if (event.action != Volume || event.isDial) {
        return;
    }
    m_repeat.stop();
    if (!std::exchange(m_went, false) && !changeVolume(event.settings)) {
        Q_EMIT feedbackRequested(event.context, false);
    }
}
