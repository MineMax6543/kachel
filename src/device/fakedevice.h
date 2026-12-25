// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/deckdevice.h"

#include <QHash>

/** In-memory device with the XL layout, for tests and for running without hardware. */
class FakeDevice : public DeckDevice
{
    Q_OBJECT
public:
    using DeckDevice::DeckDevice;

    QString id() const override;
    QString name() const override;
    int columns() const override;
    int rows() const override;
    int keyPixels() const override;
    void setKeyImage(int key, const QImage &image) override;
    void setBrightness(int percent) override;

    void press(int key);
    void release(int key);
    QImage keyImage(int key) const;
    int brightness() const;

private:
    QHash<int, QImage> m_images;
    int m_brightness = 100;
};
