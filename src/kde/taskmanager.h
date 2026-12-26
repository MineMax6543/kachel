// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "kde/programs.h"

#include <QTimer>

#include <memory>
#include <vector>

namespace KSysGuard
{
class Sensor;
}

/** Fills a view with the load of the computer and the programs that cause it. */
class TaskManager : public QObject
{
    Q_OBJECT
public:
    explicit TaskManager(QObject *parent = nullptr);
    ~TaskManager() override;

    /** Shows the first keys. Others follow with every measurement. */
    void start();
    void press(const QString &key);
    /** Leaves the page of a program. Returns false if there is none open. */
    bool back();

    static constexpr int ProgramCount = 24;

Q_SIGNALS:
    void changed(const QList<ViewKey> &keys);
    /** Whether an app could be asked to quit. */
    void ended(bool ok);

private:
    struct Tile {
        Tile();
        Tile(Tile &&) noexcept;
        ~Tile();
        QString id;
        QString label;
        QString color;
        std::vector<std::unique_ptr<KSysGuard::Sensor>> sensors; ///< added up
        QList<double> history; ///< one value per second, the newest last
    };

    void addTile(const QString &id, const QString &label, const QString &color, const QStringList &sensors);
    void measureTiles();
    void measurePrograms();
    void publish();
    ViewKey draw(const Tile &tile) const;
    QList<ViewKey> overview();
    QList<ViewKey> details(const Programs::Program &program);
    QString drawProgram(const Programs::Program &program);
    /** The picture of an icon as a data address. */
    QString iconOf(const QString &name);

    Programs m_programs;
    std::vector<Tile> m_tiles;
    QTimer m_tileTimer;
    QTimer m_programTimer;
    bool m_byMemory = false;
    QString m_selected; ///< the program whose page is open
    QList<double> m_cpuHistory; ///< of that program
    QList<double> m_memoryHistory;
    bool m_asked = false; ///< it was asked to quit
    QHash<QString, QString> m_icons;
};
