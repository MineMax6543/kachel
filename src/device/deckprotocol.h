// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>

#include <optional>

/**
 * Packet layouts of the 32-key Stream Deck family (XL). Pure functions, no I/O.
 * See docs/protocol.md; all integers are little-endian.
 */
namespace DeckProtocol
{
constexpr quint16 VendorId = 0x0fd9;
constexpr quint16 ProductIdXl = 0x006c;

constexpr int Columns = 8;
constexpr int Rows = 4;
constexpr int KeyCount = Columns * Rows;
constexpr int KeyPixels = 96;

constexpr int OutputReportSize = 1024;
constexpr int ImageHeaderSize = 8;
constexpr int ImageChunkSize = OutputReportSize - ImageHeaderSize;
constexpr int InputReportSize = 512;
constexpr int FeatureReportSize = 32;

/** Scales to the key size, rotates by 180° as the hardware expects, and encodes as JPEG. */
QByteArray encodeKeyImage(const QImage &image);
/** Splits an encoded JPEG into zero-padded output reports. */
QList<QByteArray> keyImageReports(int key, const QByteArray &jpeg);

QByteArray brightnessReport(int percent);
QByteArray showLogoReport();

/** Returns the state of every key, or nothing if this is not a key report. */
std::optional<QList<bool>> parseKeyReport(const QByteArray &report);
QString parseSerial(const QByteArray &report);
QString parseFirmware(const QByteArray &report);

struct UnitInfo {
    int rows = 0;
    int columns = 0;
    QSize keySize;
    QSize lcdSize;
};
std::optional<UnitInfo> parseUnitInfo(const QByteArray &report);
}
