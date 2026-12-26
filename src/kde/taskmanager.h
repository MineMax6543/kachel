// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/deckapp.h"
#include "kde/keyart.h"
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
class TaskManager : public DeckApp
{
    Q_OBJECT
public:
    /** For a view with room for this many keys. Large ones also get graphs over whole rows. */
    TaskManager(int columns, int rows, QObject *parent = nullptr);
    ~TaskManager() override;

    /** Other keys follow with every measurement. */
    void start() override;
    void press(const QString &key) override;
    bool back() override;

    /** Programs start here or later: the keys before may quit a program once it is open. */
    static constexpr int FirstProgram = 7;

Q_SIGNALS:
    /** Whether an app could be asked to quit. */
    void ended(bool ok);

private:
    enum class Page { Overview, Cpu, Memory, Gpu, Disk, Network };
    enum class Resource { Cpu, Memory, Gpu, Disk };
    enum class Look {
        Graph,
        Text, ///< only the value
        Cores, ///< a bar for each sensor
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
    /** What a program did lately. */
    struct Past {
        QList<double> cpu;
        QList<double> memory;
        QList<double> disk;
        QList<double> gpu;
        QList<double> gpuMemory;
    };

    static void measure(std::vector<Tile> &tiles);
    /** Looks for sensors, as drives and network devices come and go. */
    void findSensors();
    bool has(const QString &sensor) const;
    /** The names between @p group and @p sensor, for example those of all drives. */
    QStringList devices(const QString &group, const QString &sensor) const;
    void open(Page page);
    /** Collects the tiles of the open page and keeps the graphs of those it had. */
    void fillPage();
    /** Fills up the last row, as what follows is something else. */
    template<typename Keys>
    void endRow(Keys &keys) const
    {
        keys.resize((keys.size() + m_columns - 1) / m_columns * m_columns);
    }
    void fillCores(std::vector<Tile> &tiles) const;
    void fillDisks(std::vector<Tile> &tiles) const;
    void fillGpus(std::vector<Tile> &tiles) const;
    void measurePrograms();
    void publish();
    static ViewKey draw(const Tile &tile);
    QList<ViewKey> overview();
    QList<ViewKey> page();
    /** Adds the programs that use most of something. Leaves @p below rows free if it can. */
    void addPrograms(QList<ViewKey> &keys, Resource resource, int below = 0) const;
    /** Fills the last rows of a large deck with graphs, if @p keys leaves room for all of them. */
    void addStrips(QList<ViewKey> &keys, const QList<KeyArt::Strip> &strips) const;
    /** The graph of a tile that is always measured. */
    KeyArt::Strip stripOf(const QString &id) const;
    QList<ViewKey> details(const Programs::Program &program);
    QString drawProgram(const Programs::Program &program, Resource resource) const;

    const int m_columns;
    const int m_rows;
    const bool m_isLarge;
    Programs m_programs;
    std::vector<Tile> m_tiles; ///< of the first page
    std::vector<Tile> m_stripTiles; ///< only for graphs over whole rows
    Page m_page = Page::Overview;
    std::vector<Tile> m_pageTiles; ///< of the open one; a tile without ID is a gap
    std::unique_ptr<KSysGuard::SensorQuery> m_query;
    QStringList m_sensors; ///< those of devices, sorted
    QTimer m_queryTimer;
    QTimer m_tileTimer;
    QTimer m_programTimer;
    bool m_byMemory = false;
    QString m_selected; ///< the program whose page is open
    QHash<QString, Past> m_past; ///< of all programs, by ID
    QElapsedTimer m_opened; ///< since when its page is open
    bool m_asked = false; ///< it was asked to quit
};
