// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "device/deckdevice.h"

#include <QHash>

/** In-memory device of any model, for tests and for running without hardware. */
class FakeDevice : public DeckDevice
{
    Q_OBJECT
public:
    /** @p model is one of models(). */
    explicit FakeDevice(const QString &model = QStringLiteral("xl"));
    static QStringList models();

    QString id() const override;
    QString name() const override;
    QString firmware() const override;
    void setKeyImage(int slot, const QImage &image) override;
    void setScreenImage(const QImage &image) override;
    void setExitImage(const QImage &image) override;
    void setBrightness(int percent) override;

    void press(int slot);
    void release(int slot);
    void turn(int slot, int ticks);
    /** Null while the screen covers the key. */
    QImage keyImage(int slot) const;
    QImage screenImage() const;
    QImage exitImage() const;
    int brightness() const;

private:
    QHash<int, QImage> m_images;
    QImage m_screen;
    QImage m_exit;
    int m_brightness = 100;
};
