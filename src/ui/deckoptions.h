// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/deckcontroller.h"

#include <QPointer>
#include <QUrl>
#include <QtQmlIntegration>

class ProfileStore;

/** What the settings show about the chosen deck: details, screensaver and exit picture. */
class DeckOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(QString serial READ serial NOTIFY changed)
    Q_PROPERTY(QString firmware READ firmware NOTIFY changed)
    /** Whether it can show pictures. A pedal cannot. */
    Q_PROPERTY(bool hasScreen READ hasScreen NOTIFY changed)
    /** Width divided by height of the screen behind the keys. */
    Q_PROPERTY(double screenRatio READ screenRatio NOTIFY changed)
    /** 0 if the screensaver does not start by itself. */
    Q_PROPERTY(int screensaverMinutes READ screensaverMinutes WRITE setScreensaverMinutes NOTIFY changed)
    Q_PROPERTY(bool screensaverWhenLocked READ screensaverWhenLocked WRITE setScreensaverWhenLocked NOTIFY changed)
    Q_PROPERTY(QUrl screensaverPicture READ screensaverPicture NOTIFY changed)
    /** Whether the keys to go back and to scroll are at the right edge. */
    Q_PROPERTY(bool navigationRight READ navigationRight WRITE setNavigationRight NOTIFY changed)
    Q_PROPERTY(QUrl exitPicture READ exitPicture NOTIFY changed)
    Q_PROPERTY(bool asleep READ asleep NOTIFY asleepChanged)
public:
    explicit DeckOptions(ProfileStore *store, QObject *parent = nullptr);

    void setDeck(DeckController *deck);

    QString serial() const;
    QString firmware() const;
    bool hasScreen() const;
    double screenRatio() const;
    int screensaverMinutes() const;
    void setScreensaverMinutes(int minutes);
    bool screensaverWhenLocked() const;
    void setScreensaverWhenLocked(bool enabled);
    QUrl screensaverPicture() const;
    QUrl exitPicture() const;
    bool navigationRight() const;
    void setNavigationRight(bool right);
    bool asleep() const;

    /** Keep a copy of the picture. An empty address removes it. Return false if it cannot be read. */
    Q_INVOKABLE bool chooseScreensaverPicture(const QUrl &file);
    Q_INVOKABLE bool chooseExitPicture(const QUrl &file);
    Q_INVOKABLE void previewScreensaver();

    /** Path of the copy, empty for an empty address, or nothing if it is no picture. */
    std::optional<QString> import(const QUrl &file) const;

Q_SIGNALS:
    void changed();
    void asleepChanged();

private:
    Screensaver screensaver() const;

    ProfileStore *const m_store;
    QPointer<DeckController> m_deck;
};
