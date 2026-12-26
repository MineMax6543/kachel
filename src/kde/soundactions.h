// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <QHash>

class QMediaPlayer;

/** Plays sound files. */
class SoundActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Play{"kachel.sound"};
    static constexpr QLatin1StringView StopAll{"kachel.sound.stop"};

    using ActionBackend::ActionBackend;
    ~SoundActions() override;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;

    /** Number of sounds that can be heard right now. */
    int playing() const;

private:
    void play(const QString &context, const QString &file, int volume, bool repeat);
    void stop(const QString &context);
    void show(const QString &context);

    QMultiHash<QString, QMediaPlayer *> m_players; ///< by context; go on when the page changes
    QSet<QString> m_visible;
};
