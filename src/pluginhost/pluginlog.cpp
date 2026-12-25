// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginlog.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

namespace
{
// One older file is kept, so a plugin uses at most twice this much.
constexpr qint64 MaxSize = 1024 * 1024;
}

PluginLog::PluginLog(const QString &path)
    : m_file(path)
{
}

QString PluginLog::path() const
{
    return m_file.fileName();
}

void PluginLog::write(const QByteArray &output)
{
    if (m_file.isOpen() && m_file.size() + output.size() > MaxSize) {
        m_file.close();
    }
    if (!m_file.isOpen()) {
        QDir().mkpath(QFileInfo(m_file).path());
        if (QFileInfo(m_file).size() + output.size() > MaxSize) {
            const QString older = m_file.fileName() + QLatin1StringView(".old");
            QFile::remove(older);
            QFile::copy(m_file.fileName(), older);
            m_file.resize(0);
        }
        if (!m_file.open(QIODevice::Append)) {
            return;
        }
        m_file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    m_file.write(output.right(MaxSize));
    m_file.flush();
}

void PluginLog::note(const QString &text)
{
    write(QStringLiteral("[%1] %2\n").arg(QDateTime::currentDateTime().toString(Qt::ISODate), text).toUtf8());
}
