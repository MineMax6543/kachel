// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

#include <QImage>

class QPainter;

namespace KeyRenderer
{
enum class Overlay { None, Ok, Alert };

struct Key {
    QImage image; ///< may be null
    QImage background; ///< the part of a larger picture behind this key; may be null
    QString title;
    TitleStyle style;
    Overlay overlay = Overlay::None;
    bool pressed = false;
};

/** Paints a sign for success or a warning over the middle of @p area. */
void drawOverlay(QPainter &painter, Overlay overlay, const QRectF &area);
/** Paints a complete, opaque key of @p pixels. */
QImage render(const Key &key, int pixels);
}
