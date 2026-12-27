// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"

#include "bridge/bridge.h"

#include <KIconColors>
#include <KIconEngine>
#include <KIconLoader>

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QImageReader>
#include <QPainter>
#include <QUrl>

#ifdef KACHEL_LINUX_DESKTOP
#include <cairo.h>
#include <librsvg/rsvg.h>
#endif

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
constexpr qint64 MaxFileSize = 32 * 1024 * 1024;
constexpr qsizetype MaxFrames = 300;
constexpr int ShortestFrame = 50;

QImage transparent(const QSize &size)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

#ifdef KACHEL_LINUX_DESKTOP
QImage renderSvg(const QByteArray &data, const QSize &size)
{
    const std::unique_ptr<RsvgHandle, decltype(&g_object_unref)> handle(
        rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(data.constData()), gsize(data.size()), nullptr), g_object_unref);
    if (!handle) {
        return {};
    }
    QImage image = transparent(size);
    const std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create_for_data(image.bits(), CAIRO_FORMAT_ARGB32, size.width(), size.height(), int(image.bytesPerLine())), cairo_surface_destroy);
    const std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cairo(cairo_create(surface.get()), cairo_destroy);
    const RsvgRectangle viewport{0, 0, double(size.width()), double(size.height())};
    const bool ok = rsvg_handle_render_document(handle.get(), cairo.get(), &viewport, nullptr);
    cairo_surface_flush(surface.get());
    return ok ? image : QImage();
}
#else
QImage renderSvg(const QByteArray &data, const QSize &size)
{
    const rust::Slice<const uint8_t> svg(reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()));
    const rust::Vec<uint8_t> pixels = core::render_svg(svg, uint32_t(size.width()), uint32_t(size.height()));
    if (pixels.empty()) {
        return {};
    }
    return QImage(pixels.data(), size.width(), size.height(), size.width() * 4, QImage::Format_RGBA8888_Premultiplied).convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
#endif

QImage fit(const QImage &source, const QSize &size)
{
    if (source.isNull()) {
        return {};
    }
    QImage image = transparent(size);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QImage scaled = source.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    painter.drawImage((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
    return image;
}

bool looksLikeSvg(const QByteArray &data)
{
    const QByteArray head = data.left(1024).trimmed();
    return head.startsWith("<svg") || ((head.startsWith("<?xml") || head.startsWith("<!--") || head.startsWith("<!DOCTYPE")) && data.contains("<svg"));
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
    QImage image = transparent(QSize(pixels, pixels));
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

QImage ImageLoader::decode(const QByteArray &data, const QSize &size)
{
    return looksLikeSvg(data) ? renderSvg(data, size) : fit(QImage::fromData(data), size);
}

/** The content that a reference to anything but an icon stands for. */
static QByteArray read(const QString &reference)
{
    if (reference.startsWith("data:"_L1)) {
        return decodeDataUri(reference);
    }
    if (reference.trimmed().startsWith(u'<')) {
        return reference.trimmed().toUtf8();
    }
    const QString path = ImageLoader::resolveFile(reference.startsWith("file:"_L1) ? QUrl(reference).toLocalFile() : reference);
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() > MaxFileSize) {
        return {};
    }
    return file.readAll();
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
    return load(reference, QSize(pixels, pixels));
}

QImage ImageLoader::load(const QString &reference, const QSize &size)
{
    if (reference.isEmpty() || size.isEmpty()) {
        return {};
    }
    return reference.startsWith("icon:"_L1) ? themeIcon(reference.sliced(5), std::min(size.width(), size.height())) : decode(read(reference), size);
}

Animation ImageLoader::loadAnimation(const QString &reference, int pixels)
{
    const auto still = [](const QImage &image) {
        Animation animation;
        if (!image.isNull()) {
            animation.frames.append({.image = image});
        }
        return animation;
    };
    if (reference.isEmpty() || pixels <= 0 || reference.startsWith("icon:"_L1)) {
        return still(load(reference, pixels));
    }
    QByteArray data = read(reference);
    const bool mayMove = data.startsWith("GIF8") || (data.startsWith("RIFF") && data.first(std::min<qsizetype>(data.size(), 64)).contains("ANIM"));
    if (!mayMove) {
        return still(decode(data, QSize(pixels, pixels)));
    }
    QBuffer buffer(&data);
    QImageReader reader(&buffer);
    Animation animation;
    qint64 waiting = 0; // time of pictures that were skipped
    while (animation.frames.size() < MaxFrames) {
        const QImage frame = reader.read();
        if (frame.isNull()) {
            break;
        }
        // Like browsers do: some files ask for no pause at all and mean a normal one.
        const int delay = reader.nextImageDelay();
        waiting += delay <= 10 ? 100 : delay;
        if (!animation.frames.isEmpty() && animation.frames.last().duration < ShortestFrame) {
            // Too fast for the deck: the next picture takes the place of this one.
            waiting += animation.frames.last().duration;
            animation.frames.removeLast();
        }
        animation.frames.append({.image = fit(frame, QSize(pixels, pixels)), .duration = int(std::min<qint64>(waiting, 60'000))});
        waiting = 0;
    }
    return animation;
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
