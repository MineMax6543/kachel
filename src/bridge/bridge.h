// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kachel-core/src/bridge.rs.h"
#include "rust/cxx.h"

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

/** Turns simple values into those that the core, written in Rust, understands, and back. */
namespace Bridge
{
inline rust::String text(QStringView text)
{
    return rust::String::lossy(text.utf16(), size_t(text.size()));
}

inline QString text(const rust::String &text)
{
    return QString::fromUtf8(text.data(), qsizetype(text.size()));
}

inline rust::Slice<const uint8_t> bytes(const QByteArray &data)
{
    return {reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size())};
}

inline QByteArray bytes(const rust::Vec<uint8_t> &data)
{
    return QByteArray(reinterpret_cast<const char *>(data.data()), qsizetype(data.size()));
}

rust::Vec<rust::String> list(const QStringList &texts);
QStringList list(const rust::Vec<rust::String> &texts);

rust::String json(const QJsonObject &json);
QJsonObject json(const rust::String &json);
}
