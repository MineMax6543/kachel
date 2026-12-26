// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <QTimer>

/** Countdowns. They go on while their key is not shown, and say when they are over. */
class TimerActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Timer{"kachel.timer"};
    static constexpr int DefaultSeconds = 5 * 60;

    explicit TimerActions(QObject *parent = nullptr);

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

    /** For example 4:05 or 1:00:00. Parts of a second count as a whole one. */
    static QString format(qint64 milliseconds);

Q_SIGNALS:
    /** The countdown of a key is over. @p name is what its title says, if anything.
     *  The key or its deck may be gone by now. */
    void finished(const QString &context, const QString &name, const QString &device);

private:
    struct Countdown {
        qint64 length = 0;
        qint64 left = 0; ///< while it is not running
        qint64 end = 0; ///< by the clock of the computer, or 0 if it is not running
        QString name;
        QString device;
        QString image; ///< as sent last
        bool visible = false;

        qint64 remaining() const;
        bool isFresh() const;
    };

    void update();
    void show(const QString &context, Countdown &countdown);

    QHash<QString, Countdown> m_countdowns; ///< by context
    QTimer m_tick;
    QTimer m_hold;
    QString m_held;
};
