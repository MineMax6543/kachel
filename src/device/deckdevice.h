// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"

#include <QImage>
#include <QObject>
#include <QPoint>
#include <QString>

/** Numbers of what a deck has besides keys, which are counted from 0. The core uses the same. */
namespace DeckSlot
{
inline constexpr int FirstDial = 1000;
/** The small screen of the Neo. */
inline constexpr int InfoBar = 2000;
/** The part of the strip that belongs to one dial. */
inline constexpr QSize DialSize{200, 100};

constexpr bool isDial(int slot)
{
    return slot >= FirstDial && slot < InfoBar;
}
}

/** A deck of any model. Implementations never block the caller. */
class DeckDevice : public QObject
{
    Q_OBJECT
public:
    explicit DeckDevice(core::DeckModel model)
        : m_model(std::move(model))
    {
    }

    virtual QString id() const = 0;
    virtual QString name() const
    {
        return Bridge::text(m_model.name);
    }
    /** Version of the device's own software, or an empty string. */
    virtual QString firmware() const = 0;

    const core::DeckModel &model() const
    {
        return m_model;
    }
    int columns() const
    {
        return m_model.columns;
    }
    int rows() const
    {
        return m_model.rows;
    }
    int keyCount() const
    {
        return columns() * rows();
    }
    int dials() const
    {
        return m_model.dials;
    }
    /** Whether its keys can show anything. */
    bool hasScreen() const
    {
        return m_model.key_pixels > 0;
    }
    /** Size of the picture for a key, a dial or the info bar. Empty if there is none. */
    QSize pictureSize(int slot) const
    {
        return DeckSlot::isDial(slot) ? DeckSlot::DialSize : slot == DeckSlot::InfoBar ? QSize(m_model.info_width, m_model.info_height) : QSize(m_model.key_pixels, m_model.key_pixels);
    }
    /** Of the one screen behind all keys. */
    QSize screenSize() const
    {
        return {m_model.screen_width, m_model.screen_height};
    }

    /** Only the newest image per key, dial or info bar is kept; older unsent ones are dropped. */
    virtual void setKeyImage(int slot, const QImage &image) = 0;
    /** Covers all keys until they are drawn again. A null image stands for black. */
    virtual void setScreenImage(const QImage &image) = 0;
    /** What the device shows when this object is gone. A null image stands for its logo. */
    virtual void setExitImage(const QImage &image) = 0;
    virtual void setBrightness(int percent) = 0;

Q_SIGNALS:
    /** A key or dial was pressed or let go. */
    void keyChanged(int slot, bool pressed);
    /** Above 0 is clockwise. */
    void dialTurned(int slot, int ticks);
    /** Somebody touched the strip above a dial at @p position of its part. */
    void stripTouched(int slot, bool hold, QPoint position);
    /** Somebody wants to turn the page: 1 for the next one, -1 for the previous one. */
    void swiped(int offset);
    /** The device is gone. No further signals follow. */
    void disconnected();

private:
    const core::DeckModel m_model;
};
