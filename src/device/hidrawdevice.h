// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"
#include "device/deckdevice.h"

#include <QSocketNotifier>

#include <memory>

/** A Stream Deck XL reached through /dev/hidraw*. The core talks to it on a thread of its own. */
class HidrawDevice : public DeckDevice
{
    Q_OBJECT
public:
    /** Device nodes of all supported decks that are plugged in. */
    static QStringList findNodes();
    /** Returns nullptr and sets @p error if the node cannot be used. */
    static std::unique_ptr<HidrawDevice> open(const QString &node, QString *error = nullptr);

    QString id() const override;
    QString name() const override;
    int columns() const override;
    int rows() const override;
    int keyPixels() const override;
    QSize screenSize() const override;
    QString firmware() const override;

    void setKeyImage(int key, const QImage &image) override;
    void setScreenImage(const QImage &image) override;
    void setExitImage(const QImage &image) override;
    void setBrightness(int percent) override;

private:
    explicit HidrawDevice(rust::Box<core::Deck> deck);
    void deliver();

    rust::Box<core::Deck> m_deck;
    QSocketNotifier m_news;
};
