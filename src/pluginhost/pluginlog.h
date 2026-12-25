// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QFile>

/** The log of one plugin: its own output and what the app has to say about it. Limited in size. */
class PluginLog
{
public:
    explicit PluginLog(const QString &path);

    QString path() const;
    void write(const QByteArray &output);
    /** Adds a line with the time in front. */
    void note(const QString &text);

private:
    QFile m_file;
};
