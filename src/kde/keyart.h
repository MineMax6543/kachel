// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringList>

/** Parts of the SVG pictures on the keys of deck apps. A key is 96 × 96 large and black. */
namespace KeyArt
{
constexpr double Size = 96;

/** A line of text in the middle of the key. What does not fit becomes smaller, down to
 *  @p least of its size, and is cut off in the end. */
QString line(const QString &text, double baseline, double size, bool bold = false, double least = 0.8);
/** A picture that iconData() returned, in the middle. */
QString picture(const QString &data, double y, double size);
/** How full something is, from 0 to 1. */
QString bar(double y, double part, const QString &color);
/** The whole key, with @p color over the black as strong as @p strength from 0 to 1. */
QString key(const QString &content, const QString &color = QStringLiteral("#000000"), double strength = 0);
/** An icon of the theme or a file as a data address, or @p fallback if there is none. */
QString iconData(const QString &name, const QString &fallback);

/** A graph over several keys next to each other. */
struct Strip {
    QString label;
    QString value;
    QString note;
    QString color;
    QList<double> history; ///< from 0 to 1, the newest last
    qsizetype length = 0; ///< how many values there is room for
};
/** The keys from left to right. The first one also has the text. */
QStringList strip(const Strip &strip, int keys);
}
