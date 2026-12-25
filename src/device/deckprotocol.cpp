// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/deckprotocol.h"

#include <QBuffer>
#include <QPainter>
#include <QtEndian>

#include <algorithm>

namespace DeckProtocol
{
QByteArray encodeKeyImage(const QImage &image)
{
    // JPEG has no alpha channel, so flatten onto black first.
    QImage canvas(KeyPixels, KeyPixels, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    if (!image.isNull()) {
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.translate(KeyPixels, KeyPixels);
        painter.rotate(180);
        const QSize size = image.size().scaled(KeyPixels, KeyPixels, Qt::KeepAspectRatio);
        const QRect target(QPoint((KeyPixels - size.width()) / 2, (KeyPixels - size.height()) / 2), size);
        painter.drawImage(target, image);
    }

    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    buffer.open(QIODevice::WriteOnly);
    canvas.save(&buffer, "JPEG", 92);
    return jpeg;
}

QList<QByteArray> keyImageReports(int key, const QByteArray &jpeg)
{
    QList<QByteArray> reports;
    if (key < 0 || key >= KeyCount || jpeg.isEmpty()) {
        return reports;
    }
    quint16 index = 0;
    for (qsizetype offset = 0; offset < jpeg.size(); offset += ImageChunkSize, ++index) {
        const auto size = std::min<qsizetype>(ImageChunkSize, jpeg.size() - offset);
        QByteArray report(OutputReportSize, '\0');
        char *data = report.data();
        data[0] = 0x02;
        data[1] = 0x07;
        data[2] = char(key);
        data[3] = offset + size >= jpeg.size() ? 1 : 0;
        qToLittleEndian<quint16>(quint16(size), data + 4);
        qToLittleEndian<quint16>(index, data + 6);
        std::copy_n(jpeg.constData() + offset, size, data + ImageHeaderSize);
        reports.append(report);
    }
    return reports;
}

QByteArray brightnessReport(int percent)
{
    QByteArray report(FeatureReportSize, '\0');
    report[0] = 0x03;
    report[1] = 0x08;
    report[2] = char(std::clamp(percent, 0, 100));
    return report;
}

QByteArray showLogoReport()
{
    QByteArray report(FeatureReportSize, '\0');
    report[0] = 0x03;
    report[1] = 0x02;
    return report;
}

std::optional<QList<bool>> parseKeyReport(const QByteArray &report)
{
    if (report.size() < 4 || report[0] != 0x01 || report[1] != 0x00) {
        return std::nullopt;
    }
    const int count = qFromLittleEndian<quint16>(report.constData() + 2);
    if (count != KeyCount || report.size() < 4 + count) {
        return std::nullopt;
    }
    QList<bool> keys(count);
    for (int i = 0; i < count; ++i) {
        keys[i] = report[4 + i] != 0;
    }
    return keys;
}

QString parseSerial(const QByteArray &report)
{
    if (report.size() < 2 || report[0] != 0x06) {
        return {};
    }
    const auto length = std::min<qsizetype>(quint8(report[1]), report.size() - 2);
    const QByteArray text = report.mid(2, length);
    return QString::fromLatin1(text.constData()); // stops at the first NUL
}

QString parseFirmware(const QByteArray &report)
{
    if (report.size() < 14) {
        return {};
    }
    const QByteArray text = report.mid(6, 8);
    return QString::fromLatin1(text.constData());
}

std::optional<UnitInfo> parseUnitInfo(const QByteArray &report)
{
    if (report.size() < 11 || report[0] != 0x08) {
        return std::nullopt;
    }
    const auto u16 = [&report](int offset) {
        return int(qFromLittleEndian<quint16>(report.constData() + offset));
    };
    return UnitInfo{quint8(report[1]), quint8(report[2]), QSize(u16(3), u16(5)), QSize(u16(7), u16(9))};
}
}
