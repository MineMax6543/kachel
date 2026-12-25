// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/deckprotocol.h"

#include "bridge/bridge.h"

#include <QPainter>

namespace
{
/** Red, green and blue bytes of the picture, made to fit on black. */
QByteArray pixels(const QImage &image, const QSize &area)
{
    QImage canvas(area, QImage::Format_RGB888);
    canvas.fill(Qt::black);
    if (!image.isNull()) {
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSize size = image.size().scaled(area, Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint((area.width() - size.width()) / 2, (area.height() - size.height()) / 2), size), image);
    }
    return QByteArray(reinterpret_cast<const char *>(canvas.constBits()), canvas.sizeInBytes());
}
}

QByteArray DeckProtocol::keyPixels(const QImage &image)
{
    static_assert(KeyPixels % 4 == 0, "or the lines are longer than their pixels");
    return pixels(image, QSize(KeyPixels, KeyPixels));
}

QByteArray DeckProtocol::screenPixels(const QImage &image)
{
    static_assert(ScreenWidth % 4 == 0, "or the lines are longer than their pixels");
    return image.isNull() ? QByteArray() : pixels(image, QSize(ScreenWidth, ScreenHeight));
}

QByteArray DeckProtocol::encodeKeyImage(const QImage &image)
{
    return Bridge::bytes(core::encode_key_image(Bridge::bytes(keyPixels(image))));
}

QList<QByteArray> DeckProtocol::keyImageReports(int key, const QByteArray &jpeg)
{
    const QByteArray all = Bridge::bytes(core::key_image_reports(key, Bridge::bytes(jpeg)));
    QList<QByteArray> reports;
    for (qsizetype start = 0; start < all.size(); start += OutputReportSize) {
        reports.append(all.mid(start, OutputReportSize));
    }
    return reports;
}

QByteArray DeckProtocol::brightnessReport(int percent)
{
    return Bridge::bytes(core::brightness_report(percent));
}

std::optional<QList<bool>> DeckProtocol::parseKeyReport(const QByteArray &report)
{
    const auto keys = core::parse_key_report(Bridge::bytes(report));
    return keys.empty() ? std::nullopt : std::optional(QList<bool>(keys.begin(), keys.end()));
}

QString DeckProtocol::parseSerial(const QByteArray &report)
{
    return Bridge::text(core::parse_serial(Bridge::bytes(report)));
}
