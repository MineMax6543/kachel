// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

#include <QImage>

namespace KeyRenderer
{
enum class Overlay { None, Ok, Alert };

struct Key {
    QImage image; ///< may be null
    QString title;
    TitleStyle style;
    Overlay overlay = Overlay::None;
    bool pressed = false;
};

/** Paints a complete, opaque key of @p pixels. */
QImage render(const Key &key, int pixels);
}
