// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/keyart.h"

#include "core/imageloader.h"

#include <QBuffer>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>

#include <algorithm>

using namespace Qt::StringLiterals;

QString KeyArt::line(const QString &text, double baseline, double size, bool bold, double least)
{
    constexpr double Width = Size - 8;
    QFont font = QGuiApplication::font();
    font.setBold(bold);
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    const double wanted = metrics.horizontalAdvance(text) / 100;
    const double fitting = std::clamp(Width / std::max(wanted, 0.01), size * least, size);
    const QString shown = metrics.elidedText(text, Qt::ElideRight, Width / fitting * 100);
    return uR"(<text x="48" y="%1" font-size="%2" font-weight="%3">%4</text>)"_s.arg(baseline).arg(fitting, 0, 'f', 1).arg(bold ? u"bold"_s : u"normal"_s, shown.toHtmlEscaped());
}

QString KeyArt::picture(const QString &data, double y, double size)
{
    return data.isEmpty() ? QString() : uR"(<image x="%1" y="%2" width="%3" height="%3" xlink:href="%4"/>)"_s.arg((Size - size) / 2).arg(y).arg(size).arg(data);
}

QString KeyArt::bar(double y, double part, const QString &color)
{
    return uR"(<rect x="10" y="%1" width="76" height="8" rx="4" fill-opacity="0.2"/><rect x="10" y="%1" width="%2" height="8" rx="4" fill="%3"/>)"_s.arg(y).arg(76 * std::clamp(part, 0.0, 1.0), 0, 'f', 1).arg(color);
}

QString KeyArt::key(const QString &content, const QString &color, double strength)
{
    return uR"(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 96 96"><rect width="96" height="96"/><rect width="96" height="96" fill="%1" fill-opacity="%2"/><g fill="white" text-anchor="middle" font-family="%3">)"_s
               .arg(color)
               .arg(strength, 0, 'f', 2)
               .arg(QGuiApplication::font().family().toHtmlEscaped())
        + content + "</g></svg>"_L1;
}

QString KeyArt::iconData(const QString &name, const QString &fallback)
{
    static QHash<QString, QString> known;
    const QString id = name + u'\n' + fallback;
    if (const auto found = known.constFind(id); found != known.cend()) {
        return *found;
    }
    const auto symbol = [](const QString &tabler) {
        const QImage whole = ImageLoader::load("icon:"_L1 + tabler, 160);
        return whole.copy(QRect(0, 0, 104, 104).translated((whole.width() - 104) / 2, (whole.height() - 104) / 2)); // without the margin of a key
    };
    QImage image;
    if (name.startsWith("tabler-"_L1)) {
        image = symbol(name);
    } else if (!name.isEmpty()) {
        const QIcon icon = QFileInfo(name).isAbsolute() ? QIcon(name) : QIcon::fromTheme(name);
        image = icon.pixmap(QSize(104, 104), 1.0).toImage();
    }
    if (image.isNull()) {
        image = symbol(fallback);
    }
    QByteArray data;
    QBuffer buffer(&data);
    const QString address = image.isNull() || !image.save(&buffer, "PNG") ? QString() : "data:image/png;base64,"_L1 + QString::fromLatin1(data.toBase64());
    return *known.insert(id, address);
}

QStringList KeyArt::strip(const Strip &strip, int keys)
{
    constexpr double Pitch = Size + 24; // the line goes on behind the frame between two keys
    constexpr double Top = 14;
    const double width = keys * Pitch - (Pitch - Size);
    const double step = width / double(std::max<qsizetype>(strip.length - 1, 1));
    QStringList pictures;
    for (int i = 0; i < keys; ++i) {
        QString points;
        double first = 0;
        double last = 0;
        for (qsizetype value = 0; value < strip.history.size(); ++value) {
            const double x = width - step * double(strip.history.size() - 1 - value) - i * Pitch;
            if (x < -step || x > Size + step) {
                continue;
            }
            first = points.isEmpty() ? x : first;
            last = x;
            points += u"%1,%2 "_s.arg(x, 0, 'f', 1).arg(Size - 2 - std::clamp(strip.history[value], 0.0, 1.0) * (Size - 2 - Top), 0, 'f', 1);
        }
        QString content = uR"(<rect y="94" width="96" height="2" fill="%1" fill-opacity="0.4"/>)"_s.arg(strip.color);
        if (first < last) {
            content += uR"(<polygon points="%1,96 %2 %3,96" fill="%4" fill-opacity="0.35"/><polyline points="%2" fill="none" stroke="%4" stroke-width="2" stroke-linejoin="round"/>)"_s.arg(
                QString::number(first, 'f', 1), points.trimmed(), QString::number(last, 'f', 1), strip.color);
        }
        if (i == 0) {
            content += line(strip.label, 20, 15) + line(strip.value, 54, 28, true, 0.3) + line(strip.note, 78, 14);
        }
        pictures.append(key(content));
    }
    return pictures;
}
