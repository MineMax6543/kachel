// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QString>

/**
 * Turns the many ways of naming a picture into pixels. Understands
 *  - `icon:<name>`: an icon of the desktop theme, recoloured for a dark key
 *  - `data:` URIs, base64 or URL-encoded, and bare `<svg …>` text
 *  - file paths; without an extension, .svg, @2x.png, .png and others are tried
 *
 * The format is detected from the content, because plugins label it wrongly.
 */
namespace ImageLoader
{
/** Returns a square image of @p pixels, or a null image. */
QImage load(const QString &reference, int pixels);
/** The picture in a file, turned the right way up and cut to fill @p size. Null if it is no picture. */
QImage loadPhoto(const QString &path, const QSize &size);
/** The file that a reference without extension means, or an empty string. */
QString resolveFile(const QString &path);
}
