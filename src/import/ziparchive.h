// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QStringList>

#include <functional>

/** Reads zip files that come from strangers. */
namespace ZipArchive
{
struct Entry {
    QStringList path; ///< never empty, and none of the names is special
    bool executable = false;
};

/** Hands out the next piece of a file, and an empty one at its end. */
using Read = std::function<QByteArray(qint64)>;
/** Called for every file. Returns whether to go on. */
using Visit = std::function<bool(const Entry &, const Read &)>;

enum class Result {
    Done,
    Stopped, ///< by the visitor
    Unreadable,
    Unsafe, ///< tries to write outside of its folder, or is absurdly large
};

/** Fails if more than @p maxSize bytes are read. @p detail is a technical message for the log. */
Result read(const QString &file, qint64 maxSize, QString *detail, const Visit &visit);
}
