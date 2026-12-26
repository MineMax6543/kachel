// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/audiomixer.h"
#include "kde/deckapp.h"

#include <QTimer>

/**
 * A mixing desk: the speakers, the microphone and every app that plays something. Each
 * has a column with its level, louder and quieter.
 */
class MixerApp : public DeckApp
{
    Q_OBJECT
public:
    /** Fills @p columns with at least 3 @p rows. @p mixer must outlive this. */
    MixerApp(AudioMixer *mixer, int columns, int rows, QObject *parent = nullptr);

    void start() override;
    void press(const QString &key) override;
    void release() override;
    void cancel() override;

private:
    /** Adds apps that are new. Those that fell silent stay, so that nothing moves under a finger. */
    void collect();
    void publish();
    QList<ViewKey> desk() const;
    ViewKey tile(const QString &action, const QString &channel) const;
    static ViewKey button(const QString &action, const QString &channel, const QString &icon, const QString &name);
    /** Returns whether there is still something to change in this direction. */
    bool step(const QString &channel, int by);

    AudioMixer *const m_mixer;
    const int m_columns;
    const int m_rows;
    QStringList m_channels;
    QTimer m_repeat; ///< while a key is held
    QString m_held; ///< the channel that this changes
    bool m_went = false; ///< it has begun to repeat
    int m_step = 0;
};
