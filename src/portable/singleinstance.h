// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QStringList>

/** Hands the arguments of a second start to the first, where there is no D-Bus for that. */
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(QObject *parent = nullptr);

    /** If not, the other one has been told, and this one should end. */
    bool isFirst() const;

Q_SIGNALS:
    /** The first argument is the program. Relative paths belong to @p folder. */
    void activateRequested(const QStringList &arguments, const QString &folder);

private:
    void receive();

    QLockFile m_lock;
    QLocalServer m_server;
    bool m_first = false;
};
