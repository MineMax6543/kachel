// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/soundactions.h"

#include <KLocalizedString>

#include <QAudioOutput>
#include <QDir>
#include <QFileInfo>
#include <QMediaPlayer>

#include <algorithm>

using namespace Qt::StringLiterals;

static ActionDefinition define(QLatin1StringView uuid, const QString &name, const QString &icon, const QString &tooltip)
{
    ActionDefinition action;
    action.uuid = uuid;
    action.name = name;
    action.icon = icon;
    action.tooltip = tooltip;
    action.states = {StateDefinition{.image = icon}};
    return action;
}

SoundActions::~SoundActions()
{
    qDeleteAll(m_players);
}

QString SoundActions::id() const
{
    return u"kachel.sound"_s;
}

QString SoundActions::category() const
{
    return i18nc("category of actions that play sound files", "Soundboard");
}

QString SoundActions::categoryIcon() const
{
    return u"icon:tabler-music"_s;
}

QList<ActionDefinition> SoundActions::actions() const
{
    return {
        define(Play, i18n("Play Sound"), u"icon:tabler-music"_s, i18n("Plays a sound file")),
        define(StopAll, i18n("Stop All Sounds"), u"icon:tabler-player-stop"_s, i18n("Stops the sounds that this app plays")),
    };
}

QUrl SoundActions::settingsComponent(const QString &action) const
{
    return action == Play ? QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/SoundSettings.qml"_s) : QUrl();
}

void SoundActions::appear(const ActionEvent &event)
{
    if (event.action == Play) {
        m_visible.insert(event.context);
        show(event.context);
    }
}

void SoundActions::disappear(const ActionEvent &event)
{
    m_visible.remove(event.context);
}

int SoundActions::playing() const
{
    return int(m_players.size());
}

/** A key looks different while it can be heard. */
void SoundActions::show(const QString &context)
{
    if (m_visible.contains(context)) {
        Q_EMIT imageRequested(context, m_players.contains(context) ? u"icon:tabler-player-stop"_s : QString(), -1);
    }
}

void SoundActions::stop(const QString &context)
{
    const auto players = m_players.values(context);
    m_players.remove(context);
    for (QMediaPlayer *player : players) {
        player->disconnect(this);
        player->stop();
        player->deleteLater();
    }
    show(context);
}

void SoundActions::play(const QString &context, const QString &file, int volume, bool repeat)
{
    auto *player = new QMediaPlayer(this);
    auto *output = new QAudioOutput(player);
    // What people hear as half as loud is less than half as strong.
    output->setVolume(QAudio::convertVolume(float(std::clamp(volume, 0, 100)) / 100, QAudio::LogarithmicVolumeScale, QAudio::LinearVolumeScale));
    player->setAudioOutput(output);
    player->setLoops(repeat ? int(QMediaPlayer::Infinite) : 1);
    m_players.insert(context, player);
    const auto finish = [this, context, player] {
        if (m_players.remove(context, player) > 0) {
            player->deleteLater();
            show(context);
        }
    };
    connect(player, &QMediaPlayer::mediaStatusChanged, this, [finish](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            finish();
        }
    });
    connect(player, &QMediaPlayer::errorOccurred, this, [this, context, finish] {
        finish();
        Q_EMIT feedbackRequested(context, false);
    });
    player->setSource(QUrl::fromLocalFile(file));
    player->play();
    show(context);
}

void SoundActions::keyDown(const ActionEvent &event)
{
    if (event.action == StopAll) {
        const auto contexts = m_players.uniqueKeys();
        for (const QString &context : contexts) {
            stop(context);
        }
        return;
    }
    const QString again = event.settings["again"_L1].toString(u"restart"_s);
    if (m_players.contains(event.context) && again != "overlap"_L1) {
        stop(event.context);
        if (again == "stop"_L1) {
            return;
        }
    }
    QString file = event.settings["path"_L1].toString();
    if (file.startsWith("~/"_L1)) {
        file.replace(0, 1, QDir::homePath());
    }
    if (!QFileInfo(file).isFile()) {
        Q_EMIT feedbackRequested(event.context, false);
        return;
    }
    play(event.context, file, event.settings["volume"_L1].toInt(100), event.settings["repeat"_L1].toBool());
}
