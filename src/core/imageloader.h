// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QList>
#include <QString>

/** Pictures that follow each other, over and over. */
struct Animation {
    struct Frame {
        QImage image;
        int duration = 0; ///< in milliseconds
    };
    QList<Frame> frames; ///< empty if there is no picture

    bool isAnimated() const
    {
        return frames.size() > 1;
    }
    QImage image(qsizetype frame = 0) const
    {
        return frames.value(frame).image;
    }
};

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
/** Draws the content of a picture file. Can be used in any thread. */
QImage decode(const QByteArray &data, const QSize &size);
/** The same for any shape, with the picture whole and in the middle. Icons stay square. */
QImage load(const QString &reference, const QSize &size);
/** All pictures of an animated GIF or WebP, or the only one of anything else. */
Animation loadAnimation(const QString &reference, int pixels);
/** The picture in a file, turned the right way up and cut to fill @p size. Null if it is no picture. */
QImage loadPhoto(const QString &path, const QSize &size);
/** The file that a reference without extension means, or an empty string. */
QString resolveFile(const QString &path);
}
