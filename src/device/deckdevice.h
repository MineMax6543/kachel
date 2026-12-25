// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QObject>
#include <QString>

/** A button device. Implementations never block the caller. */
class DeckDevice : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;
    virtual QString name() const = 0;
    virtual int columns() const = 0;
    virtual int rows() const = 0;
    virtual int keyPixels() const = 0;
    /** Of the one screen behind all keys. */
    virtual QSize screenSize() const = 0;
    /** Version of the device's own software, or an empty string. */
    virtual QString firmware() const = 0;
    int keyCount() const
    {
        return columns() * rows();
    }

    /** Only the newest image per key is kept; older unsent ones are dropped. */
    virtual void setKeyImage(int key, const QImage &image) = 0;
    /** Covers all keys until they are drawn again. A null image stands for black. */
    virtual void setScreenImage(const QImage &image) = 0;
    /** What the device shows when this object is gone. A null image stands for its logo. */
    virtual void setExitImage(const QImage &image) = 0;
    virtual void setBrightness(int percent) = 0;

Q_SIGNALS:
    void keyChanged(int key, bool pressed);
    /** The device is gone. No further signals follow. */
    void disconnected();
};
