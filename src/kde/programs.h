// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QString>

#include <memory>

namespace KSysGuard
{
class Processes;
}

/** What runs on this computer, with all processes of an app taken together. */
class Programs
{
public:
    struct Program {
        QString id; ///< stays the same while it runs
        QString name;
        QString icon; ///< of the theme, or a file; may be empty
        double cpu = 0; ///< from 0 to 1, of all processors together
        double memory = 0; ///< in bytes, without what it shares with others
        QList<qint64> processes;
        QList<qint64> roots; ///< those that no other process of the program has started
        bool isApp = false; ///< started by the user, unlike parts of the desktop and services
    };

    Programs();
    ~Programs();

    /** Measures again. The load is that since the last call, so the first one finds none. */
    void update();
    const QList<Program> &all() const;
    const Program *find(const QString &id) const;
    /** In bytes. */
    double totalMemory() const;

    /**
     * Asks an app to quit, or kills it if @p force is set. Refuses anything that is no app, and
     * Kachel itself. Returns whether every signal could be sent.
     */
    bool end(const QString &id, bool force);
    static bool mayEnd(const Program &program);

    /** The ID of the app that a control group of systemd belongs to, or an empty string. */
    static QString appOf(const QString &controlGroup);

private:
    struct Look {
        QString name;
        QString icon;
    };

    const std::unique_ptr<KSysGuard::Processes> m_processes;
    QList<Program> m_programs;
    QHash<QString, Look> m_looks; ///< by the ID of the app
};
