// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/dialstrip.h"

#include "device/deckdevice.h"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr auto Title = R"({"key":"title","type":"text","rect":[16,10,136,24],"alignment":"left","font":{"size":16,"weight":600}})";
constexpr auto Icon = R"({"key":"icon","type":"pixmap","rect":[16,40,48,48]})";
constexpr auto Value = R"({"key":"value","type":"text","rect":[76,40,108,32],"alignment":"right","font":{"size":24,"weight":600}})";

/** A colour, or a gradient like "0:#ff0000,0.5:yellow" from left to right. */
QBrush brush(const QJsonValue &value, const QRectF &rect, const QColor &fallback)
{
    const QString text = value.toString();
    if (!text.contains(u':')) {
        const QColor color = QColor::fromString(text);
        return color.isValid() ? color : fallback;
    }
    QLinearGradient gradient(rect.topLeft(), rect.topRight());
    const auto stops = QStringView(text).split(u',');
    for (const QStringView stop : stops) {
        const QColor color = QColor::fromString(stop.mid(stop.indexOf(u':') + 1).trimmed());
        const double place = stop.left(stop.indexOf(u':')).toDouble();
        if (color.isValid() && place >= 0 && place <= 1) {
            gradient.setColorAt(place, color);
        }
    }
    return gradient;
}

/** The whole outline of a bar. */
QPainterPath outline(const QRectF &rect, int subtype)
{
    QPainterPath path;
    if (subtype == 2) {
        path.addPolygon(QPolygonF{rect.bottomLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()});
    } else if (subtype == 3) {
        const double middle = rect.center().x();
        path.addPolygon(QPolygonF{rect.topLeft(), QPointF(middle, rect.bottom()), rect.topRight(), rect.bottomRight(), rect.bottomLeft(), rect.topLeft()});
    } else if (subtype == 0 || subtype == 1) {
        path.addRect(rect);
    } else {
        path.addRoundedRect(rect, rect.height() / 2, rect.height() / 2);
    }
    return path;
}

double share(const QJsonObject &item)
{
    const QJsonObject range = item["range"_L1].toObject();
    const double first = range["min"_L1].toDouble(0);
    const double last = range["max"_L1].toDouble(100);
    const QJsonValue value = item["value"_L1];
    const double number = value.isString() ? value.toString().toDouble() : value.toDouble();
    return last == first ? 0 : std::clamp((number - first) / (last - first), 0.0, 1.0);
}

void drawBar(QPainter &painter, const QJsonObject &item, QRectF rect, bool pointer)
{
    const double border = std::max(item["border_w"_L1].toDouble(2), 0.0);
    const QRectF whole = rect;
    if (pointer) {
        rect.setHeight(std::clamp(item["bar_h"_L1].toDouble(10), 1.0, rect.height()));
    }
    const int subtype = item["subtype"_L1].toInt(4);
    const double part = share(item);
    const QRectF inner = rect.adjusted(border / 2, border / 2, -border / 2, -border / 2);
    const QPainterPath path = outline(inner, subtype);
    painter.fillPath(path, brush(item["bar_bg_c"_L1], inner, Qt::darkGray));
    const QBrush fill = brush(item["bar_fill_c"_L1], inner, Qt::white);
    if (!pointer) {
        QRectF filled = inner;
        if (subtype == 1 || subtype == 3) { // from the middle to either side
            const double middle = inner.center().x();
            const double end = inner.left() + part * inner.width();
            filled.setLeft(std::min(middle, end));
            filled.setRight(std::max(middle, end));
        } else {
            filled.setWidth(part * inner.width());
        }
        painter.save();
        painter.setClipRect(filled, Qt::IntersectClip);
        painter.fillPath(path, fill);
        painter.restore();
    }
    if (border > 0) {
        painter.strokePath(path, QPen(brush(item["bar_border_c"_L1], inner, Qt::white), border));
    }
    if (pointer) {
        const double size = std::max(whole.bottom() - rect.bottom(), 4.0);
        const double x = inner.left() + part * inner.width();
        QPainterPath triangle;
        triangle.addPolygon(QPolygonF{{x, whole.bottom() - size}, {x + size * 0.7, whole.bottom()}, {x - size * 0.7, whole.bottom()}});
        painter.fillPath(triangle, fill);
    }
}

void drawText(QPainter &painter, const QJsonObject &item, const QRectF &rect, const TitleStyle *style)
{
    QString text = item["value"_L1].isDouble() ? QString::number(item["value"_L1].toDouble()) : item["value"_L1].toString();
    text = text.section(u'\n', 0, 0);
    if (text.isEmpty()) {
        return;
    }
    const QJsonObject wanted = item["font"_L1].toObject();
    QFont font;
    font.setPixelSize(std::clamp(int(wanted["size"_L1].toDouble(16)), 1, 100));
    font.setWeight(QFont::Weight(std::clamp(wanted["weight"_L1].toInt(400), 100, 1000)));
    QColor color = brush(item["color"_L1], rect, Qt::white).color();
    if (style) {
        if (!style->family.isEmpty()) {
            font.setFamily(style->family);
        }
        if (style->bold) {
            font.setBold(true);
        }
        font.setItalic(style->italic);
        font.setUnderline(style->underline);
        color = style->color;
    }
    painter.setFont(font);
    painter.setPen(color);
    const QString side = item["alignment"_L1].toString(u"center"_s);
    const Qt::Alignment alignment = Qt::AlignVCenter | (side == "left"_L1 ? Qt::AlignLeft : side == "right"_L1 ? Qt::AlignRight : Qt::AlignHCenter);
    if (item["text-overflow"_L1].toString(u"ellipsis"_s) == "ellipsis"_L1) {
        text = QFontMetricsF(font, painter.device()).elidedText(text, Qt::ElideRight, rect.width());
    }
    painter.save();
    painter.setClipRect(rect, Qt::IntersectClip);
    painter.drawText(rect, int(alignment) | Qt::TextSingleLine, text);
    painter.restore();
}

/** What the layout says about an item, with the changes that came later. */
QJsonObject current(QJsonObject item, const QJsonObject &values)
{
    const QJsonValue changed = values[item["key"_L1].toString()];
    if (!changed.isObject()) {
        if (!changed.isUndefined() && !changed.isNull()) {
            item["value"_L1] = changed;
        }
        return item;
    }
    const QJsonObject changes = changed.toObject();
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        if (const QString name = it.key(); name != "key"_L1 && name != "type"_L1 && name != "rect"_L1) {
            item[name] = *it;
        }
    }
    return item;
}
}

QJsonObject DialStrip::layout(const QString &name)
{
    QByteArrayList items;
    const auto bar = [](const char *key, const char *rest) {
        return QByteArray(R"({"key":")") + key + R"(",)" + rest + '}';
    };
    if (name == "$A0"_L1) {
        items = {R"({"key":"full-canvas","type":"pixmap","rect":[0,0,200,100]})", Title, R"({"key":"canvas","type":"pixmap","rect":[16,34,136,54],"zOrder":1})"};
    } else if (name == "$A1"_L1) {
        items = {Title, Icon, Value};
    } else if (name == "$B1"_L1) {
        items = {Title, Icon, Value, bar("indicator", R"("type":"bar","rect":[76,74,108,12],"border_w":0)")};
    } else if (name == "$B2"_L1) {
        items = {Title, Icon, Value, bar("indicator", R"("type":"gbar","rect":[76,74,108,20],"bar_h":12,"border_w":0,"bar_bg_c":"0:#ff0000,0.33:#a6d4ec,0.66:#f4b675,1:#00ff00")")};
    } else if (name == "$C1"_L1) {
        items = {Title,
                 R"({"key":"icon1","type":"pixmap","rect":[16,40,24,24]})",
                 R"({"key":"icon2","type":"pixmap","rect":[16,68,24,24]})",
                 bar("indicator1", R"("type":"bar","rect":[48,46,136,12],"border_w":0)"),
                 bar("indicator2", R"("type":"bar","rect":[48,74,136,12],"border_w":0)")};
    } else {
        items = {Title, R"({"key":"icon","type":"pixmap","rect":[76,40,48,48]})"};
    }
    return QJsonDocument::fromJson(R"({"items":[)" + items.join(',') + "]}").object();
}

void DialStrip::merge(QJsonObject &values, const QJsonObject &changes)
{
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const QJsonValue before = values[it.key()];
        if (!it->isObject() && !before.isObject()) {
            values[it.key()] = *it;
            continue;
        }
        QJsonObject item = before.toObject();
        if (!before.isObject() && !before.isUndefined()) {
            item["value"_L1] = before;
        }
        if (it->isObject()) {
            const QJsonObject changed = it->toObject();
            for (auto part = changed.begin(); part != changed.end(); ++part) {
                item[part.key()] = *part;
            }
        } else {
            item["value"_L1] = *it;
        }
        values[it.key()] = item;
    }
}

QImage DialStrip::render(const Strip &strip, double scale, const Loader &load)
{
    constexpr QRectF Canvas{QPointF(), QSizeF(DeckSlot::DialSize)};
    QImage canvas((Canvas.size() * scale).toSize(), QImage::Format_RGB32);
    canvas.fill(Qt::black);
    QPainter painter(&canvas);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    painter.scale(scale, scale);
    if (!strip.background.isNull()) {
        painter.drawImage(Canvas, strip.background);
    }

    QList<QJsonObject> items;
    const QJsonArray list = strip.layout["items"_L1].toArray();
    for (const QJsonValue &item : list) {
        items.append(current(item.toObject(), strip.values));
    }
    std::ranges::stable_sort(items, {}, [](const QJsonObject &item) {
        return item["zOrder"_L1].toDouble(0);
    });
    for (QJsonObject &item : items) {
        const QJsonArray place = item["rect"_L1].toArray();
        const QRectF rect(place[0].toDouble(), place[1].toDouble(), place[2].toDouble(), place[3].toDouble());
        if (!item["enabled"_L1].toBool(true) || !rect.intersects(Canvas)) {
            continue;
        }
        const QString key = item["key"_L1].toString();
        const QString type = item["type"_L1].toString();
        const bool isTitle = key == "title"_L1;
        painter.setOpacity(std::clamp(item["opacity"_L1].toDouble(1), 0.0, 1.0));
        if (item.contains("background"_L1)) {
            painter.fillRect(rect, brush(item["background"_L1], rect, Qt::transparent));
        }
        if (type == "text"_L1) {
            if (isTitle && !strip.title.trimmed().isEmpty()) {
                item["value"_L1] = strip.title;
            }
            if (!isTitle || strip.style.visible) {
                drawText(painter, item, rect, isTitle ? &strip.style : nullptr);
            }
        } else if (type == "pixmap"_L1) {
            const QString reference = item["value"_L1].toString();
            const QImage image = !reference.isEmpty() ? load(reference, (rect.size() * scale).toSize().boundedTo(canvas.size())) : key == "icon"_L1 ? strip.icon : QImage();
            if (!image.isNull()) {
                const QSizeF size = QSizeF(image.size()).scaled(rect.size(), Qt::KeepAspectRatio);
                painter.drawImage(QRectF(rect.center() - QPointF(size.width() / 2, size.height() / 2), size), image);
            }
        } else if (type == "bar"_L1 || type == "gbar"_L1) {
            drawBar(painter, item, rect, type == "gbar"_L1);
        }
    }
    painter.setOpacity(1);
    if (strip.overlay != KeyRenderer::Overlay::None) {
        KeyRenderer::drawOverlay(painter, strip.overlay, Canvas);
    }
    return canvas;
}
