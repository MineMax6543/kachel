// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/hidrawdevice.h"

#include <QPainter>

namespace
{
/** Red, green and blue bytes of the picture, made to fit on black. Empty without an area. */
rust::Slice<const uint8_t> pixels(const QImage &image, const QSize &area, QImage &canvas)
{
    if (area.isEmpty()) {
        return {};
    }
    canvas = QImage(area, QImage::Format_RGB888);
    Q_ASSERT(canvas.bytesPerLine() == area.width() * 3); // all models have widths that make it so
    canvas.fill(Qt::black);
    if (!image.isNull()) {
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSize size = image.size().scaled(area, Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint((area.width() - size.width()) / 2, (area.height() - size.height()) / 2), size), image);
    }
    return {canvas.constBits(), size_t(canvas.sizeInBytes())};
}
}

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
    : DeckDevice(core::deck_model(*deck))
    , m_deck(std::move(deck))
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
        case core::DeckEventKind::Turned:
            Q_EMIT dialTurned(event.key, event.value);
            break;
        case core::DeckEventKind::Touched:
            Q_EMIT stripTouched(event.key, event.pressed, QPoint(event.x, event.y));
            break;
        case core::DeckEventKind::Swiped:
            Q_EMIT swiped(event.value);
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

QString HidrawDevice::firmware() const
{
    return Bridge::text(m_deck->firmware());
}

void HidrawDevice::setKeyImage(int slot, const QImage &image)
{
    QImage canvas;
    m_deck->set_key_image(slot, pixels(image, pictureSize(slot), canvas));
}

void HidrawDevice::setScreenImage(const QImage &image)
{
    QImage canvas;
    m_deck->set_screen_image(image.isNull() ? rust::Slice<const uint8_t>() : pixels(image, screenSize(), canvas));
}

void HidrawDevice::setExitImage(const QImage &image)
{
    QImage canvas;
    m_deck->set_exit_image(image.isNull() ? rust::Slice<const uint8_t>() : pixels(image, screenSize(), canvas));
}

void HidrawDevice::setBrightness(int percent)
{
    m_deck->set_brightness(percent);
}
