// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/mediaactions.h"

#include "kde/audiomixer.h"

#include <KLocalizedString>

#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <algorithm>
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
    return {
        define(Media, i18n("Media Control"), u"tabler-player-play"_s, i18n("Plays, pauses or skips what the current player plays")),
        define(NowPlaying, i18n("Now Playing"), u"tabler-music"_s, i18n("Shows the cover and title of what is playing. Press to play or pause.")),
        define(Volume, i18n("Volume"), u"tabler-volume"_s, i18n("Changes or mutes the speakers, the microphone or a single app")),
    };
}

QUrl MediaActions::settingsComponent(const QString &action) const
{
    const QString name = action == Media ? u"Media"_s : action == NowPlaying ? u"NowPlaying"_s : u"Volume"_s;
    return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/%1Settings.qml"_s.arg(name));
}

void MediaActions::appear(const ActionEvent &event)
{
    // Not before they are needed.
    event.action == Volume ? m_mixer->start() : m_players.start();
    refresh(event.context, m_keys[event.context] = {event.action, event.settings, {}, {}});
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
            image = muted ? u"icon:tabler-volume-off"_s : command == "down"_L1 ? u"icon:tabler-volume-2"_s : u"icon:tabler-volume"_s;
        }
    } else {
        const auto track = m_players.current();
        if (key.action == NowPlaying) {
            if (track) {
                loadCover(track->cover);
                image = track->cover == m_coverUrl ? m_cover : QString();
                title = key.settings["showTitle"_L1].toBool(true) ? track->title : QString();
            }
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

void MediaActions::keyDown(const ActionEvent &event)
{
    bool ok = false;
    const QString command = event.settings["command"_L1].toString();
    if (event.action == Volume) {
        ok = changeVolume(event.settings);
        if (ok && (command.isEmpty() || command == "up"_L1 || command == "down"_L1)) {
            m_repeated = event.settings;
            m_repeat.start(450ms);
        }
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

void MediaActions::keyUp(const ActionEvent &event)
{
    Q_UNUSED(event)
    m_repeat.stop();
}
