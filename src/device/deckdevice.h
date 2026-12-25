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
    int keyCount() const
    {
        return columns() * rows();
    }

    /** Only the newest image per key is kept; older unsent ones are dropped. */
    virtual void setKeyImage(int key, const QImage &image) = 0;
    virtual void setBrightness(int percent) = 0;

Q_SIGNALS:
    void keyChanged(int key, bool pressed);
    /** The device is gone. No further signals follow. */
    void disconnected();
};
