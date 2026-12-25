// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/fakedevice.h"

#include "device/deckprotocol.h"

QString FakeDevice::id() const
{
    return QStringLiteral("fake-xl");
}

QString FakeDevice::name() const
{
    return QStringLiteral("Virtual Deck XL");
}

int FakeDevice::columns() const
{
    return DeckProtocol::Columns;
}

int FakeDevice::rows() const
{
    return DeckProtocol::Rows;
}

int FakeDevice::keyPixels() const
{
    return DeckProtocol::KeyPixels;
}

QSize FakeDevice::screenSize() const
{
    return QSize(DeckProtocol::ScreenWidth, DeckProtocol::ScreenHeight);
}

QString FakeDevice::firmware() const
{
    return {};
}

void FakeDevice::setKeyImage(int key, const QImage &image)
{
    m_images.insert(key, image);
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

void FakeDevice::press(int key)
{
    Q_EMIT keyChanged(key, true);
}

void FakeDevice::release(int key)
{
    Q_EMIT keyChanged(key, false);
}

QImage FakeDevice::keyImage(int key) const
{
    return m_images.value(key);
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
