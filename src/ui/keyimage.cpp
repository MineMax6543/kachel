// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/keyimage.h"

#include <QPainter>
#include <QPainterPath>

KeyImage::KeyImage(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &KeyImage::lookChanged, this, [this] {
        update();
    });
}

QImage KeyImage::image() const
{
    return m_image;
}

void KeyImage::setImage(const QImage &image)
{
    m_image = image;
    update();
    Q_EMIT imageChanged();
}

void KeyImage::paint(QPainter *painter)
{
    const QRectF rect = boundingRect();
    const double radius = rect.width() * m_roundness;
    QPainterPath shape;
    shape.addRoundedRect(rect, radius, radius);
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    painter->fillPath(shape, m_backdrop);
    if (!m_image.isNull()) {
        // A brush instead of a clip keeps the corners smooth.
        QBrush brush(m_image);
        brush.setTransform(QTransform::fromScale(rect.width() / m_image.width(), rect.height() / m_image.height()));
        painter->fillPath(shape, brush);
    }
}
