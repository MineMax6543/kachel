// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/keyrenderer.h"

#include <QJsonObject>

#include <functional>

/**
 * Draws the part of the touch strip above a dial. A layout says what is where, and the action
 * fills in the values. The format is the one of Elgato's SDK, see docs/plugins.md.
 */
namespace DialStrip
{
struct Strip {
    QJsonObject layout;
    QJsonObject values; ///< by the name of the item
    QImage icon; ///< for an item of this name without a value
    QString title; ///< wins over what the action wrote there, if it is not empty
    TitleStyle style;
    QImage background;
    KeyRenderer::Overlay overlay = KeyRenderer::Overlay::None;
};

/** Turns the reference to a picture into one that fits into a size. */
using Loader = std::function<QImage(const QString &reference, const QSize &size)>;

/** One of the layouts that come with the app, such as $B1. Any other name gives the plainest. */
QJsonObject layout(const QString &name);
/** Adds new values to those that are there. */
void merge(QJsonObject &values, const QJsonObject &changes);
/** @p scale is 1 for the deck. */
QImage render(const Strip &strip, double scale, const Loader &load);
}
