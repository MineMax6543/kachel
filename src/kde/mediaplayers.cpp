// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/mediaplayers.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
const QString Prefix = u"org.mpris.MediaPlayer2."_s;
const QString Path = u"/org/mpris/MediaPlayer2"_s;
const QString PlayerInterface = u"org.mpris.MediaPlayer2.Player"_s;
const QString PropertiesInterface = u"org.freedesktop.DBus.Properties"_s;

bool isPlayer(const QString &service)
{
    // The daemon of playerctl only repeats what another player says.
    return service.startsWith(Prefix) && service != Prefix + "playerctld"_L1;
}
}

/** One media player on the bus. */
class RemotePlayer : public QObject
{
    Q_OBJECT
public:
    explicit RemotePlayer(const QString &name)
        : service(name)
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.connect(service, Path, PropertiesInterface, u"PropertiesChanged"_s, this, SLOT(handleChange(QString, QVariantMap, QStringList)));
        QDBusMessage call = QDBusMessage::createMethodCall(service, Path, PropertiesInterface, u"GetAll"_s);
        call.setArguments({PlayerInterface});
        auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            watcher->deleteLater();
            const QDBusPendingReply<QVariantMap> reply = *watcher;
            if (reply.isValid()) {
                take(reply.value());
            }
        });
    }

    const QString service;
    QString status;
    MediaPlayers::Track track;

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void handleChange(const QString &interface, const QVariantMap &properties, const QStringList &)
    {
        if (interface == PlayerInterface) {
            take(properties);
        }
    }

private:
    void take(const QVariantMap &properties)
    {
        if (const auto it = properties.find(u"PlaybackStatus"_s); it != properties.end()) {
            status = it->toString();
            track.playing = status == "Playing"_L1;
        }
        if (const auto it = properties.find(u"Metadata"_s); it != properties.end()) {
            const auto metadata = qdbus_cast<QVariantMap>(*it);
            track.title = metadata[u"xesam:title"_s].toString();
            track.artist = metadata[u"xesam:artist"_s].toStringList().join(u", "_s);
            track.cover = QUrl(metadata[u"mpris:artUrl"_s].toString());
        }
        Q_EMIT changed();
    }
};

MediaPlayers::MediaPlayers(QObject *parent)
    : QObject(parent)
{
}

MediaPlayers::~MediaPlayers() = default;

void MediaPlayers::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    QDBusConnection bus = QDBusConnection::sessionBus();
    auto *watcher = new QDBusServiceWatcher(u"org.mpris.MediaPlayer2*"_s, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &service, const QString &, const QString &owner) {
        remove(service);
        if (!owner.isEmpty()) {
            add(service);
        }
    });
    const QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/"_s, u"org.freedesktop.DBus"_s, u"ListNames"_s);
    auto *names = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(names, &QDBusPendingCallWatcher::finished, this, [this, names] {
        names->deleteLater();
        const QDBusPendingReply<QStringList> reply = *names;
        const QStringList services = reply.isValid() ? reply.value() : QStringList();
        for (const QString &service : services) {
            add(service);
        }
    });
}

void MediaPlayers::add(const QString &service)
{
    if (!isPlayer(service) || std::ranges::any_of(m_players, [&service](const auto &player) {
            return player->service == service;
        })) {
        return;
    }
    RemotePlayer *player = m_players.emplace_back(std::make_unique<RemotePlayer>(service)).get();
    connect(player, &RemotePlayer::changed, this, [this, player] {
        update(player);
    });
}

void MediaPlayers::remove(const QString &service)
{
    if (std::erase_if(m_players, [&service](const auto &player) {
            return player->service == service;
        })) {
        update(nullptr);
    }
}

void MediaPlayers::update(RemotePlayer *player)
{
    const bool othersPlay = std::ranges::any_of(m_players, [player](const auto &other) {
        return other.get() != player && other->track.playing;
    });
    if (player && player->track.playing && !othersPlay) {
        const auto it = std::ranges::find(m_players, player, &std::unique_ptr<RemotePlayer>::get);
        std::rotate(m_players.begin(), it, it + 1);
    }
    const std::optional<Track> now = current();
    if (now != m_current) {
        m_current = now;
        Q_EMIT changed();
    }
}

const RemotePlayer *MediaPlayers::active() const
{
    const auto playing = std::ranges::find_if(m_players, [](const auto &player) {
        return player->track.playing;
    });
    if (playing != m_players.end()) {
        return playing->get();
    }
    const auto paused = std::ranges::find(m_players, "Paused"_L1, [](const auto &player) {
        return player->status;
    });
    if (paused != m_players.end()) {
        return paused->get();
    }
    return m_players.empty() ? nullptr : m_players.front().get();
}

std::optional<MediaPlayers::Track> MediaPlayers::current() const
{
    const RemotePlayer *player = active();
    return player ? std::optional(player->track) : std::nullopt;
}

bool MediaPlayers::send(const QString &command)
{
    const RemotePlayer *player = active();
    if (!player) {
        return false;
    }
    QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(player->service, Path, PlayerInterface, command));
    return true;
}

#include "mediaplayers.moc"
