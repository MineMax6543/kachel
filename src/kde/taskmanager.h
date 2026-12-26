// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "kde/programs.h"

#include <QElapsedTimer>
#include <QTimer>

#include <memory>
#include <vector>

namespace KSysGuard
{
class Sensor;
class SensorQuery;
}

/**
 * Fills a view with the load of the computer and the programs that cause it. The first page shows
 * all in short, and leads to one page each for the parts of the computer and for every program.
 */
class TaskManager : public QObject
{
    Q_OBJECT
public:
    /** @p columns is the width of the deck in keys. */
    explicit TaskManager(int columns, QObject *parent = nullptr);
    ~TaskManager() override;

    /** Shows the first keys. Others follow with every measurement. */
    void start();
    void press(const QString &key);
    /** Goes one page back. Returns false on the first one. */
    bool back();

    static constexpr int ProgramCount = 24;
    /** Programs start here or later: the keys before may quit a program once it is open. */
    static constexpr int FirstProgram = 7;

Q_SIGNALS:
    void changed(const QList<ViewKey> &keys);
    /** Whether an app could be asked to quit. */
    void ended(bool ok);

private:
    enum class Page { Overview, Cpu, Memory, Gpu, Disk, Network };
    enum class Resource { Cpu, Memory, Gpu, Disk };
    enum class Look {
        Graph,
        Text, ///< only the value
        Level, ///< how full something is; its sensors are what is used and the total
    };

    struct Tile {
        Tile();
        Tile(Tile &&) noexcept;
        Tile &operator=(Tile &&) noexcept;
        ~Tile();
        QString id;
        QString label;
        QString color;
        Look look = Look::Graph;
        QString temperature; ///< the file with that of a drive
        QString note;
        std::vector<std::unique_ptr<KSysGuard::Sensor>> sensors; ///< added up
        QList<double> history; ///< one value per second, the newest last
    };

    static Tile makeTile(const QString &id, const QString &label, const QString &color, const QStringList &sensors, Look look = Look::Graph);
    static void measure(std::vector<Tile> &tiles);
    /** Looks for sensors, as drives and network devices come and go. */
    void findSensors();
    bool has(const QString &sensor) const;
    /** The names between @p group and @p sensor, for example those of all drives. */
    QStringList devices(const QString &group, const QString &sensor) const;
    void open(Page page);
    /** Collects the tiles of the open page and keeps the graphs of those it had. */
    void fillPage();
    void fillDisks(std::vector<Tile> &tiles) const;
    void fillGpus(std::vector<Tile> &tiles) const;
    void measurePrograms();
    void publish();
    static ViewKey draw(const Tile &tile);
    QList<ViewKey> overview();
    QList<ViewKey> page();
    /** Adds the programs that use most of something. */
    void addPrograms(QList<ViewKey> &keys, Resource resource);
    QList<ViewKey> details(const Programs::Program &program);
    QString drawProgram(const Programs::Program &program, Resource resource);
    /** The picture of an icon as a data address. */
    QString iconOf(const QString &name);

    const int m_columns;
    Programs m_programs;
    std::vector<Tile> m_tiles; ///< of the first page
    Page m_page = Page::Overview;
    std::vector<Tile> m_pageTiles; ///< of the open one; a tile without ID is a gap
    std::unique_ptr<KSysGuard::SensorQuery> m_query;
    QStringList m_sensors; ///< those of devices, sorted
    QTimer m_queryTimer;
    QTimer m_tileTimer;
    QTimer m_programTimer;
    bool m_byMemory = false;
    QString m_selected; ///< the program whose page is open
    QList<double> m_cpuHistory; ///< of that program
    QList<double> m_memoryHistory;
    QList<double> m_diskHistory;
    QList<double> m_gpuHistory;
    QList<double> m_gpuMemoryHistory;
    QElapsedTimer m_opened; ///< since when its page is open
    bool m_asked = false; ///< it was asked to quit
    QHash<QString, QString> m_icons;
};
