// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/fakedevice.h"

FakeDevice::FakeDevice(const QString &model)
    : DeckDevice(core::model_of(Bridge::text(model)))
{
    Q_ASSERT(keyCount() > 0);
}

QStringList FakeDevice::models()
{
    return Bridge::list(core::model_ids());
}

QString FakeDevice::id() const
{
    return QStringLiteral("fake-") + Bridge::text(model().id);
}

QString FakeDevice::name() const
{
    return DeckDevice::name().replace(QLatin1String("Stream Deck"), QLatin1String("Virtual Deck"));
}

QString FakeDevice::firmware() const
{
    return {};
}

void FakeDevice::setKeyImage(int slot, const QImage &image)
{
    m_images.insert(slot, image);
}

void FakeDevice::setScreenImage(const QImage &image)
{
    m_images.clear();
    m_screen = image;
}

void FakeDevice::setExitImage(const QImage &image)
{
    m_exit = image;
}

void FakeDevice::setBrightness(int percent)
{
    m_brightness = percent;
}

void FakeDevice::press(int slot)
{
    Q_EMIT keyChanged(slot, true);
}

void FakeDevice::release(int slot)
{
    Q_EMIT keyChanged(slot, false);
}

void FakeDevice::turn(int slot, int ticks)
{
    Q_EMIT dialTurned(slot, ticks);
}

QImage FakeDevice::keyImage(int slot) const
{
    return m_images.value(slot);
}

QImage FakeDevice::screenImage() const
{
    return m_screen;
}

QImage FakeDevice::exitImage() const
{
    return m_exit;
}

int FakeDevice::brightness() const
{
    return m_brightness;
}
