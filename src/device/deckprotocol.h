// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>

#include <optional>

/** Packets of the Stream Deck XL. See docs/protocol.md; the core does the work. */
namespace DeckProtocol
{
constexpr int Columns = 8;
constexpr int Rows = 4;
constexpr int KeyCount = Columns * Rows;
constexpr int KeyPixels = 96;

constexpr int ScreenWidth = 1024;
constexpr int ScreenHeight = 600;

constexpr int OutputReportSize = 1024;
constexpr int ImageHeaderSize = 8;
constexpr int ImageChunkSize = OutputReportSize - ImageHeaderSize;
constexpr int FeatureReportSize = 32;

/** The picture in the size of a key, as red, green and blue bytes. */
QByteArray keyPixels(const QImage &image);
/** The same for the whole screen. Empty for a null image. */
QByteArray screenPixels(const QImage &image);
/** Rotates by 180° as the hardware expects, and encodes as JPEG. */
QByteArray encodeKeyImage(const QImage &image);
/** Splits an encoded JPEG into zero-padded output reports. */
QList<QByteArray> keyImageReports(int key, const QByteArray &jpeg);
QByteArray brightnessReport(int percent);
/** Returns the state of every key, or nothing if this is not a key report. */
std::optional<QList<bool>> parseKeyReport(const QByteArray &report);
QString parseSerial(const QByteArray &report);
}
