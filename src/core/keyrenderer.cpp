// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/keyrenderer.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

namespace
{
constexpr double Units = 72; // Elgato defines font sizes for a key of this size
constexpr double Margin = 4;

void drawTitle(QPainter &painter, const QString &title, const TitleStyle &style)
{
    const QStringList lines = title.split(QLatin1Char('\n'));
    QFont font;
    if (!style.family.isEmpty()) {
        font.setFamily(style.family);
    }
    font.setBold(style.bold);
    font.setItalic(style.italic);
    font.setUnderline(style.underline);
    font.setHintingPreference(QFont::PreferNoHinting);

    // Shrinks long titles instead of cutting them off, down to what is still readable.
    double size = style.size;
    const auto widest = [&] {
        font.setPixelSize(100);
        const QFontMetricsF metrics(font);
        double width = 0;
        for (const QString &line : lines) {
            width = std::max(width, metrics.horizontalAdvance(line));
        }
        return width / 100;
    }();
    if (widest * size > Units - 2 * Margin) {
        size = std::max((Units - 2 * Margin) / widest, std::min(7.0, size));
    }

    // QFont only takes whole pixels, so lay out at 100 px and scale down.
    const QFontMetricsF metrics(font);
    const double scale = size / 100;
    const double lineHeight = metrics.height() * scale;
    const double height = lineHeight * double(lines.size());
    double top = Margin / 2;
    if (style.alignment == TitleStyle::Alignment::Middle) {
        top = (Units - height) / 2;
    } else if (style.alignment == TitleStyle::Alignment::Bottom) {
        top = Units - Margin / 2 - height;
    }

    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const double width = metrics.horizontalAdvance(lines[i]) * scale;
        QPainterPath line;
        line.setFillRule(Qt::WindingFill);
        line.addText(0, 0, font, lines[i]);
        QTransform transform;
        transform.translate((Units - width) / 2, top + double(i) * lineHeight + metrics.ascent() * scale);
        transform.scale(scale, scale);
        path.addPath(transform.map(line));
    }
    // A thin contrasting outline keeps the text readable on any picture.
    const QColor outline = style.color.lightnessF() > 0.4 ? QColor(0, 0, 0, 170) : QColor(255, 255, 255, 170);
    painter.strokePath(path, QPen(outline, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.fillPath(path, style.color);
}
}

void KeyRenderer::drawOverlay(QPainter &painter, Overlay overlay, const QRectF &area)
{
    painter.fillRect(area, QColor(0, 0, 0, 120));
    painter.save();
    painter.translate(area.center() - QPointF(Units / 2, Units / 2));
    const QPointF center(Units / 2, Units / 2);
    if (overlay == Overlay::Ok) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0x27, 0xae, 0x60));
        painter.drawEllipse(center, 18, 18);
        painter.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(QPolygonF{{28, 37}, {34, 43}, {45, 30}});
    } else {
        painter.setPen(QPen(QColor(0xf6, 0x74, 0x00), 6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(QColor(0xf6, 0x74, 0x00));
        painter.drawPolygon(QPolygonF{{36, 20}, {53, 50}, {19, 50}});
        painter.setPen(QPen(Qt::white, 4, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(36, 29), QPointF(36, 39));
        painter.drawPoint(QPointF(36, 47));
    }
    painter.restore();
}

QImage KeyRenderer::render(const Key &key, int pixels)
{
    QImage canvas(pixels, pixels, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    QPainter painter(&canvas);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    painter.scale(pixels / Units, pixels / Units);
    if (!key.background.isNull()) {
        painter.drawImage(QRectF(0, 0, Units, Units), key.background);
    }
    painter.save();
    if (key.pressed) {
        painter.translate(Units / 2, Units / 2);
        painter.scale(0.86, 0.86);
        painter.translate(-Units / 2, -Units / 2);
    }
    if (!key.image.isNull()) {
        painter.drawImage(QRectF(0, 0, Units, Units), key.image);
    }
    if (key.style.visible && !key.title.trimmed().isEmpty()) {
        drawTitle(painter, key.title, key.style);
    }
    painter.restore();
    if (key.overlay != Overlay::None) {
        drawOverlay(painter, key.overlay, QRectF(0, 0, Units, Units));
    }
    return canvas;
}
