// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/hidrawdevice.h"

#include "device/deckprotocol.h"

QStringList HidrawDevice::findNodes()
{
    return Bridge::list(core::find_nodes());
}

std::unique_ptr<HidrawDevice> HidrawDevice::open(const QString &node, QString *error)
{
    try {
        return std::unique_ptr<HidrawDevice>(new HidrawDevice(core::open(Bridge::text(node))));
    } catch (const rust::Error &problem) {
        if (error) {
            *error = QString::fromUtf8(problem.what());
        }
        return nullptr;
    }
}

HidrawDevice::HidrawDevice(rust::Box<core::Deck> deck)
    : m_deck(std::move(deck))
    , m_news(m_deck->descriptor(), QSocketNotifier::Read)
{
    connect(&m_news, &QSocketNotifier::activated, this, &HidrawDevice::deliver);
}

void HidrawDevice::deliver()
{
    while (true) {
        const core::DeckEvent event = m_deck->next_event();
        switch (event.kind) {
        case core::DeckEventKind::Key:
            Q_EMIT keyChanged(event.key, event.pressed);
            break;
        case core::DeckEventKind::Gone:
            Q_EMIT disconnected();
            break;
        default:
            return;
        }
    }
}

QString HidrawDevice::id() const
{
    return Bridge::text(m_deck->serial());
}

QString HidrawDevice::name() const
{
    return QStringLiteral("Stream Deck XL");
}

int HidrawDevice::columns() const
{
    return DeckProtocol::Columns;
}

int HidrawDevice::rows() const
{
    return DeckProtocol::Rows;
}

int HidrawDevice::keyPixels() const
{
    return DeckProtocol::KeyPixels;
}

QSize HidrawDevice::screenSize() const
{
    return QSize(DeckProtocol::ScreenWidth, DeckProtocol::ScreenHeight);
}

QString HidrawDevice::firmware() const
{
    return Bridge::text(m_deck->firmware());
}

void HidrawDevice::setKeyImage(int key, const QImage &image)
{
    m_deck->set_key_image(key, Bridge::bytes(DeckProtocol::keyPixels(image)));
}

void HidrawDevice::setScreenImage(const QImage &image)
{
    m_deck->set_screen_image(Bridge::bytes(DeckProtocol::screenPixels(image)));
}

void HidrawDevice::setExitImage(const QImage &image)
{
    m_deck->set_exit_image(Bridge::bytes(DeckProtocol::screenPixels(image)));
}

void HidrawDevice::setBrightness(int percent)
{
    m_deck->set_brightness(percent);
}
