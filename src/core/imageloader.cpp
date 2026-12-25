// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"

#include <KIconColors>
#include <KIconEngine>
#include <KIconLoader>

#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QPainter>
#include <QUrl>

#include <cairo.h>
#include <librsvg/rsvg.h>

#include <memory>

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 MaxFileSize = 32 * 1024 * 1024;

QImage square(int pixels)
{
    QImage image(pixels, pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

QImage renderSvg(const QByteArray &data, int pixels)
{
    const std::unique_ptr<RsvgHandle, decltype(&g_object_unref)> handle(
        rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(data.constData()), gsize(data.size()), nullptr), g_object_unref);
    if (!handle) {
        return {};
    }
    QImage image = square(pixels);
    const std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create_for_data(image.bits(), CAIRO_FORMAT_ARGB32, pixels, pixels, int(image.bytesPerLine())), cairo_surface_destroy);
    const std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cairo(cairo_create(surface.get()), cairo_destroy);
    const RsvgRectangle viewport{0, 0, double(pixels), double(pixels)};
    const bool ok = rsvg_handle_render_document(handle.get(), cairo.get(), &viewport, nullptr);
    cairo_surface_flush(surface.get());
    return ok ? image : QImage();
}

QImage fit(const QImage &source, int pixels)
{
    if (source.isNull()) {
        return {};
    }
    QImage image = square(pixels);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QImage scaled = source.scaled(pixels, pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    painter.drawImage((pixels - scaled.width()) / 2, (pixels - scaled.height()) / 2, scaled);
    return image;
}

bool looksLikeSvg(const QByteArray &data)
{
    const QByteArray head = data.left(1024).trimmed();
    return head.startsWith("<svg") || ((head.startsWith("<?xml") || head.startsWith("<!--") || head.startsWith("<!DOCTYPE")) && data.contains("<svg"));
}

QImage decode(const QByteArray &data, int pixels)
{
    return looksLikeSvg(data) ? renderSvg(data, pixels) : fit(QImage::fromData(data), pixels);
}

/** Whether an icon has a single dark colour and would vanish on a key. */
bool isDarkSymbol(const QImage &image)
{
    qint64 weight = 0;
    qint64 light = 0;
    qint64 colorful = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() > 200 && color.value() > 150) {
                return false; // has light parts of its own, like the prompt of a terminal
            }
            weight += color.alpha();
            light += qint64(color.alpha()) * color.value();
            colorful += qint64(color.alpha()) * (color.value() * color.hsvSaturation() / 255);
        }
    }
    return weight > 0 && light / weight < 110 && colorful / weight < 40;
}

QImage themeIcon(const QString &name, int pixels)
{
    // Monochrome theme icons follow the colour scheme; keys are always dark.
    const QIcon icon(new KIconEngine(name, KIconColors(QColor(Qt::white)), KIconLoader::global()));
    const int size = pixels * 5 / 8;
    QImage pixmap = icon.pixmap(QSize(size, size), 1.0).toImage();
    if (pixmap.isNull()) {
        return {};
    }
    if (isDarkSymbol(pixmap)) {
        // Not every icon theme supports being recoloured.
        QPainter painter(&pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(pixmap.rect(), Qt::white);
    }
    QImage image = square(pixels);
    QPainter painter(&image);
    painter.drawImage(QRect((pixels - size) / 2, (pixels - size) / 2, size, size), pixmap);
    return image;
}

QByteArray decodeDataUri(const QString &uri)
{
    const qsizetype comma = uri.indexOf(u',');
    if (comma < 0) {
        return {};
    }
    const QStringView header = QStringView(uri).left(comma);
    const QStringView body = QStringView(uri).sliced(comma + 1);
    if (header.contains("base64"_L1, Qt::CaseInsensitive)) {
        return QByteArray::fromBase64(body.toLatin1());
    }
    // Many plugins skip the encoding, so only decode what is really encoded.
    const QByteArray raw = body.toUtf8();
    return raw.trimmed().startsWith('<') && !raw.contains("%3E") && !raw.contains("%3e") && !raw.contains("%23") ? raw : QByteArray::fromPercentEncoding(raw);
}
}

QString ImageLoader::resolveFile(const QString &path)
{
    if (QFileInfo(path).isFile()) {
        return path;
    }
    for (const auto suffix : {".svg"_L1, "@2x.png"_L1, ".png"_L1, ".gif"_L1, ".jpg"_L1, ".jpeg"_L1, ".webp"_L1}) {
        if (const QString candidate = path + suffix; QFileInfo(candidate).isFile()) {
            return candidate;
        }
    }
    return {};
}

QImage ImageLoader::load(const QString &reference, int pixels)
{
    if (reference.isEmpty() || pixels <= 0) {
        return {};
    }
    if (reference.startsWith("icon:"_L1)) {
        return themeIcon(reference.sliced(5), pixels);
    }
    if (reference.startsWith("data:"_L1)) {
        return decode(decodeDataUri(reference), pixels);
    }
    if (reference.trimmed().startsWith(u'<')) {
        return decode(reference.trimmed().toUtf8(), pixels);
    }
    const QString path = resolveFile(reference.startsWith("file:"_L1) ? QUrl(reference).toLocalFile() : reference);
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > MaxFileSize) {
        return {};
    }
    return decode(file.readAll(), pixels);
}

QImage ImageLoader::loadPhoto(const QString &path, const QSize &size)
{
    if (path.isEmpty()) {
        return {};
    }
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true); // the end of the name may be wrong
    reader.setAutoTransform(true);
    const bool turned = reader.transformation() & QImageIOHandler::TransformationRotate90;
    if (const QSize whole = reader.size(); whole.isValid()) {
        // Saves time and memory with large photos, and keeps drawings sharp.
        reader.setScaledSize(whole.scaled(turned ? size.transposed() : size, Qt::KeepAspectRatioByExpanding));
    }
    const QImage read = reader.read();
    if (read.isNull()) {
        return {};
    }
    const QImage image = read.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    return image.copy(QRect(QPoint((image.width() - size.width()) / 2, (image.height() - size.height()) / 2), size));
}
