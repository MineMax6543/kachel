// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QUrl>

#include <memory>
#include <optional>
#include <vector>

class RemotePlayer;

/** Finds the running media players, such as browsers and music apps, and controls them. */
class MediaPlayers : public QObject
{
    Q_OBJECT
public:
    struct Track {
        QString title;
        QString artist;
        QUrl cover;
        bool playing = false;

        bool operator==(const Track &) const = default;
    };

    explicit MediaPlayers(QObject *parent = nullptr);
    ~MediaPlayers() override;

    void start();
    /** Of the player that plays, or else played last. */
    std::optional<Track> current() const;
    /** Sends PlayPause, Next, Previous or Stop to that player. Returns false if there is none. */
    bool send(const QString &command);

Q_SIGNALS:
    void changed();

private:
    void add(const QString &service);
    void remove(const QString &service);
    void update(RemotePlayer *player);
    const RemotePlayer *active() const;

    /** The one that started to play last comes first. */
    std::vector<std::unique_ptr<RemotePlayer>> m_players;
    std::optional<Track> m_current;
    bool m_started = false;
};
