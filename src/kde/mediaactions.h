// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/deckapp.h"
#include "kde/mediaplayers.h"

#include <QTimer>

class AudioMixer;
class QNetworkAccessManager;

/** Controlling music and videos, and the volume of devices and apps. */
class MediaActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Media{"kachel.media"};
    static constexpr QLatin1StringView NowPlaying{"kachel.nowplaying"};
    static constexpr QLatin1StringView Volume{"kachel.volume"};
    static constexpr QLatin1StringView Mixer{"kachel.mixer"};

    /** @p mixer must outlive the actions. */
    explicit MediaActions(AudioMixer *mixer, QObject *parent = nullptr);
    ~MediaActions() override;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void settingsEdited(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void keyUp(const ActionEvent &event) override;
    void dialTurned(const ActionEvent &event, int ticks, bool pressed) override;
    void dialTouched(const ActionEvent &event, bool hold, QPoint position) override;
    void viewKeyDown(const QString &context, const QString &key) override;
    void viewKeyUp(const QString &context) override;
    bool viewBack(const QString &context) override;
    void viewClosed(const QString &context) override;

private:
    struct Key {
        QString action;
        QJsonObject settings;
        bool isDial = false;
        QString image; ///< as sent last
        QString title;
        QJsonObject strip;
    };

    void refresh();
    void refresh(const QString &context, Key &key);
    bool changeVolume(const QJsonObject &settings);
    void loadCover(const QUrl &url);

    AudioMixer *const m_mixer;
    DeckApps m_apps{this};
    MediaPlayers m_players;
    QHash<QString, Key> m_keys; ///< the visible ones, by context
    QTimer m_repeat; ///< changes the volume while a key is held
    QJsonObject m_repeated;
    bool m_went = false; ///< it has begun to repeat
    std::unique_ptr<QNetworkAccessManager> m_network;
    QUrl m_coverUrl;
    QString m_cover; ///< an ImageLoader reference
};
