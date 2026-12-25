// SPDX-License-Identifier: GPL-3.0-or-later
#include "import/ziparchive.h"

#include <QFile>

#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
constexpr int MaxEntries = 100'000;
constexpr int MaxDepth = 64;
}

// libarchive is used instead of KArchive because the files made by Elgato's packing tool have no
// sizes in their entry headers, and KZip cannot read those.
ZipArchive::Result ZipArchive::read(const QString &file, qint64 maxSize, QString *detail, const Visit &visit)
{
    const std::unique_ptr<archive, decltype(&archive_read_free)> zip(archive_read_new(), archive_read_free);
    archive_read_support_format_zip(zip.get());
    if (archive_read_open_filename(zip.get(), QFile::encodeName(file).constData(), 256 * 1024) != ARCHIVE_OK) {
        *detail = QString::fromUtf8(archive_error_string(zip.get()));
        return Result::Unreadable;
    }
    const auto unsafe = [detail](const QString &reason) {
        *detail = reason;
        return Result::Unsafe;
    };
    qint64 total = 0;
    int entries = 0;
    archive_entry *header = nullptr;
    while (true) {
        const int status = archive_read_next_header(zip.get(), &header);
        if (status == ARCHIVE_EOF) {
            return Result::Done;
        }
        if (status < ARCHIVE_WARN) {
            *detail = QString::fromUtf8(archive_error_string(zip.get()));
            return Result::Unreadable;
        }
        const char *utf8 = archive_entry_pathname_utf8(header);
        QString name = utf8 ? QString::fromUtf8(utf8) : QFile::decodeName(archive_entry_pathname(header));
        name.replace(u'\\', u'/'); // some programs for Windows write it this way
        const Entry entry{name.split(u'/', Qt::SkipEmptyParts), (archive_entry_perm(header) & 0111) != 0};
        const bool special = std::ranges::any_of(entry.path, [](const QString &part) {
            return part == "."_L1 || part == ".."_L1 || part.contains(QChar::Null);
        });
        if (name.startsWith(u'/') || special || entry.path.isEmpty() || entry.path.size() > MaxDepth) {
            return unsafe(u"Unsafe file name: "_s + name);
        }
        if (++entries > MaxEntries) {
            return unsafe(u"Too many files"_s);
        }
        if (archive_entry_filetype(header) == AE_IFDIR || name.endsWith(u'/')) {
            continue;
        }
        if (archive_entry_filetype(header) != AE_IFREG || archive_entry_hardlink(header)) {
            return unsafe(u"Contains a link or device: "_s + name);
        }
        bool damaged = false;
        const Read read = [&](qint64 size) {
            QByteArray data(size, Qt::Uninitialized);
            const la_ssize_t got = archive_read_data(zip.get(), data.data(), size_t(size));
            damaged |= got < 0;
            data.truncate(std::max<qsizetype>(got, 0));
            total += data.size();
            return total > maxSize ? QByteArray() : data;
        };
        const bool goOn = visit(entry, read);
        if (total > maxSize) {
            return unsafe(u"Too large"_s);
        }
        if (damaged) {
            *detail = QString::fromUtf8(archive_error_string(zip.get()));
            return Result::Unreadable;
        }
        if (!goOn) {
            return Result::Stopped;
        }
    }
}
