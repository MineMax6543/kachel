// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/taskmanager.h"

#include "kde/keyart.h"
#include "kde/systemactions.h"

#include <KLocalizedString>

#include <formatter/Formatter.h>
#include <sensors/Sensor.h>
#include <sensors/SensorQuery.h>

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr qsizetype KeyLength = 60; ///< of the graph on one key
constexpr qsizetype StripLength = 120; ///< and of one over a whole row
using KeyArt::key, KeyArt::line, KeyArt::picture;
constexpr QLatin1StringView ProgramPrefix{"program:"};
const QString CpuColor = u"#3daee9"_s;
const QString MemoryColor = u"#9b59b6"_s;
const QString GpuColor = u"#27ae60"_s;
const QString DiskColor = u"#f67400"_s;
const QString NetworkColor = u"#1abc9c"_s;
const QString HeatColor = u"#da4453"_s;

void append(QList<double> &history, double value, qsizetype length)
{
    history.append(value);
    if (history.size() > length) {
        history.removeFirst();
    }
}

QString percent(double part)
{
    const double value = part * 100;
    return i18nc("load in percent", "%1%", QLocale().toString(value, 'f', value >= 0.05 && value < 9.95 ? 1 : 0));
}

QString format(double value, KSysGuard::Unit unit)
{
    const bool whole = value < 1024 || unit == KSysGuard::UnitPercent || unit == KSysGuard::UnitCelsius || value / KSysGuard::Formatter::scaleDownFactor(value, unit) >= 99.95;
    // Without the invisible space that the text has before the unit; some fonts have no glyph for it.
    return KSysGuard::Formatter::formatValue(value, unit, KSysGuard::MetricPrefixAutoAdjust, KSysGuard::FormatOptionShowNull, whole ? 0 : 1).remove(QChar(0x200b));
}

/** Shortens names of devices, which can be very long. */
QString shortened(const QString &text)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(12);
    return QFontMetricsF(font).elidedText(text, Qt::ElideRight, KeyArt::Size - 10);
}

/** What the kernel calls a drive. */
QString modelOf(const QString &drive)
{
    QFile file("/sys/block/"_L1 + drive + "/device/model"_L1);
    QString model = file.open(QFile::ReadOnly) ? QString::fromUtf8(file.readAll()).simplified() : QString();
    if (model.startsWith("WDC "_L1)) {
        model.remove(0, 4); // it says so twice
    }
    return model.isEmpty() ? drive : model;
}

QString sizeOf(const QString &drive)
{
    QFile file("/sys/block/"_L1 + drive + "/size"_L1);
    const double sectors = file.open(QFile::ReadOnly) ? file.readAll().trimmed().toDouble() : 0; // always of 512 bytes
    return sectors > 0 ? format(sectors * 512, KSysGuard::UnitByte) : QString();
}

/** Only NVMe drives: asking others for their temperature can wake them up. */
QString temperatureFileOf(const QString &drive)
{
    const QDir device("/sys/block/"_L1 + drive + "/device"_L1);
    const QStringList found = drive.startsWith("nvme"_L1) ? device.entryList({u"hwmon*"_s}, QDir::Dirs) : QStringList();
    return found.isEmpty() ? QString() : device.filePath(found.first() + "/temp1_input"_L1);
}

/** Where a partition with this UUID is found, preferably the top of the system. */
QString mountPointOf(const QString &uuid)
{
    QString device;
    const auto links = QDir(u"/dev/disk/by-uuid"_s).entryInfoList(QDir::Files | QDir::System);
    for (const QFileInfo &link : links) {
        if (link.fileName().compare(uuid, Qt::CaseInsensitive) == 0) {
            device = link.canonicalFilePath();
        }
    }
    QFile file(u"/proc/self/mounts"_s);
    if (device.isEmpty() || !file.open(QFile::ReadOnly)) {
        return {};
    }
    QString best;
    for (const QByteArray &mount : file.readAll().split('\n')) {
        const QList<QByteArray> parts = mount.split(' ');
        if (parts.size() < 2 || !parts.first().startsWith("/dev/") || QFileInfo(QFile::decodeName(parts.first())).canonicalFilePath() != device) {
            continue;
        }
        const QString path = QFile::decodeName(QByteArray(parts.at(1)).replace("\\040", " "));
        if (best.isEmpty() || path.size() < best.size()) {
            best = path;
        }
    }
    return best;
}

double highest(const QList<double> &history)
{
    return history.isEmpty() ? 0 : *std::ranges::max_element(history);
}

/** The part that fits on one key. */
QList<double> recent(const QList<double> &history)
{
    return history.last(std::min(history.size(), KeyLength));
}

QList<double> scaled(const QList<double> &history, double top)
{
    QList<double> parts;
    for (const double one : history) {
        parts.append(std::clamp(one / std::max(top, 1e-9), 0.0, 1.0));
    }
    return parts;
}

QString peak(const QString &value)
{
    return i18nc("the highest value of a graph, on a key", "Peak %1", value);
}

QString graph(const QString &label, const QString &value, const QList<double> &history, double top, const QString &color, const QString &note = {})
{
    return SystemActions::draw({label, value, scaled(recent(history), top), color, note});
}
}

TaskManager::Tile::Tile() = default;
TaskManager::Tile::Tile(Tile &&) noexcept = default;
TaskManager::Tile &TaskManager::Tile::operator=(Tile &&) noexcept = default;
TaskManager::Tile::~Tile() = default;

TaskManager::TaskManager(int columns, int rows, QObject *parent)
    : DeckApp(parent)
    , m_columns(columns)
    , m_rows(rows)
    , m_isLarge(columns >= 7 && rows >= 4)
{
    m_tiles.push_back(makeTile(u"cpu"_s, i18nc("processor, short", "CPU"), CpuColor, {u"cpu/all/usage"_s}));
    m_tiles.push_back(makeTile(u"temperature"_s, i18nc("temperature of the processor, short", "CPU temp."), HeatColor, {u"cpu/all/averageTemperature"_s}));
    m_tiles.push_back(makeTile(u"memory"_s, i18nc("RAM, short", "Memory"), MemoryColor, {u"memory/physical/usedPercent"_s}));
    m_tiles.push_back(makeTile(u"gpu"_s, i18nc("graphics card, short", "GPU"), GpuColor, {u"gpu/all/usage"_s}));
    m_tiles.push_back(makeTile(u"disk"_s, i18nc("storage, short", "Disk"), DiskColor, {u"disk/all/read"_s, u"disk/all/write"_s}));
    m_tiles.push_back(makeTile(u"network"_s, i18nc("short", "Network"), NetworkColor, {u"network/all/download"_s, u"network/all/upload"_s}));
    if (m_isLarge) {
        m_stripTiles.push_back(makeTile(u"download"_s, i18nc("on a key", "Download"), NetworkColor, {u"network/all/download"_s}));
        m_stripTiles.push_back(makeTile(u"upload"_s, i18nc("on a key", "Upload"), NetworkColor, {u"network/all/upload"_s}));
    }

    m_tileTimer.setInterval(1s);
    connect(&m_tileTimer, &QTimer::timeout, this, [this] {
        measure(m_tiles);
        measure(m_stripTiles);
        measure(m_pageTiles);
        publish();
    });
    m_programTimer.setInterval(2s);
    connect(&m_programTimer, &QTimer::timeout, this, [this] {
        measurePrograms();
        publish();
    });
    m_queryTimer.setInterval(5s);
    connect(&m_queryTimer, &QTimer::timeout, this, &TaskManager::findSensors);
}

TaskManager::~TaskManager() = default;

TaskManager::Tile TaskManager::makeTile(const QString &id, const QString &label, const QString &color, const QStringList &sensors, Look look)
{
    Tile tile;
    tile.id = id;
    tile.label = label;
    tile.color = color;
    tile.look = look;
    for (const QString &sensor : sensors) {
        tile.sensors.push_back(std::make_unique<KSysGuard::Sensor>(sensor));
    }
    return tile;
}

void TaskManager::findSensors()
{
    m_query = std::make_unique<KSysGuard::SensorQuery>(u"(cpu/cpu[0-9]+|disk/[^/]+|gpu/gpu[0-9]+|network/[^/]+)/[^/]+"_s);
    connect(m_query.get(), &KSysGuard::SensorQuery::finished, this, [this](KSysGuard::SensorQuery *query) {
        QStringList sensors = query->sensorIds();
        QCollator order(QLocale::c());
        order.setNumericMode(true); // the tenth core after the ninth
        std::ranges::sort(sensors, [&order](const QString &a, const QString &b) {
            return order.compare(a, b) < 0;
        });
        if (sensors != m_sensors) {
            m_sensors = sensors;
            fillPage();
            publish();
        }
    });
    m_query->execute();
}

bool TaskManager::has(const QString &sensor) const
{
    return m_sensors.contains(sensor);
}

QStringList TaskManager::devices(const QString &group, const QString &sensor) const
{
    QStringList found;
    for (const QString &id : m_sensors) {
        const QStringList parts = id.split(u'/');
        if (parts.size() == 3 && parts[0] == group && parts[1] != "all"_L1 && parts[2] == sensor) {
            found.append(parts[1]);
        }
    }
    return found;
}

void TaskManager::open(Page page)
{
    if (page == Page::Gpu) {
        if (devices(u"gpu"_s, u"usage"_s).isEmpty()) {
            return;
        }
        m_programs.measureGpu();
    }
    m_page = page;
    m_pageTiles.clear();
    fillPage();
    // Do not wait for the clock to show the first values.
    QTimer::singleShot(300ms, this, [this] {
        measure(m_pageTiles);
        publish();
    });
}

void TaskManager::fillPage()
{
    std::vector<Tile> tiles;
    const auto add = [&tiles](const QString &sensor, const QString &label, const QString &color, Look look = Look::Graph) {
        tiles.push_back(makeTile(sensor, label, color, {sensor}, look));
    };
    switch (m_page) {
    case Page::Overview:
        break;
    case Page::Cpu: {
        add(u"cpu/all/usage"_s, i18nc("processor, short", "CPU"), CpuColor);
        add(u"cpu/all/user"_s, i18nc("load by programs, on a key", "Programs"), CpuColor);
        add(u"cpu/all/system"_s, i18nc("load by the system, on a key", "System"), CpuColor);
        add(u"cpu/all/averageTemperature"_s, i18nc("on a key", "Temperature"), HeatColor);
        add(u"cpu/all/maximumTemperature"_s, i18nc("the hottest core, on a key", "Hottest"), HeatColor);
        add(u"cpu/all/averageFrequency"_s, i18nc("speed of the processor, on a key", "Clock"), u"#fdbc4b"_s);
        add(u"cpu/all/maximumFrequency"_s, i18nc("the fastest core, on a key", "Fastest"), u"#fdbc4b"_s);
        fillCores(tiles);
        break;
    }
    case Page::Memory:
        add(u"memory/physical/used"_s, i18nc("memory, on a key", "Used"), MemoryColor);
        add(u"memory/physical/application"_s, i18nc("memory used by programs, on a key", "Programs"), MemoryColor);
        add(u"memory/physical/cache"_s, i18nc("memory, on a key", "Cache"), MemoryColor);
        add(u"memory/physical/free"_s, i18nc("memory, on a key", "Free"), MemoryColor);
        add(u"memory/swap/used"_s, i18nc("memory, on a key", "Swap"), MemoryColor);
        break;
    case Page::Gpu:
        fillGpus(tiles);
        break;
    case Page::Disk:
        fillDisks(tiles);
        break;
    case Page::Network:
        add(u"network/all/download"_s, i18nc("on a key", "Download"), NetworkColor);
        add(u"network/all/upload"_s, i18nc("on a key", "Upload"), NetworkColor);
        add(u"network/all/totalDownload"_s, i18nc("amount of data, on a key", "Downloaded"), NetworkColor, Look::Text);
        add(u"network/all/totalUpload"_s, i18nc("amount of data, on a key", "Uploaded"), NetworkColor, Look::Text);
        endRow(tiles);
        for (const QString &device : devices(u"network"_s, u"download"_s)) {
            const QString path = "network/"_L1 + device;
            tiles.push_back(makeTile(path, shortened(device), NetworkColor, {path + "/download"_L1, path + "/upload"_L1}));
        }
        break;
    }
    for (Tile &tile : tiles) {
        const auto old = std::ranges::find(m_pageTiles, tile.id, &Tile::id);
        if (!tile.id.isEmpty() && old != m_pageTiles.end()) {
            tile.sensors.swap(old->sensors);
            tile.history.swap(old->history);
            if (!tile.temperature.isEmpty()) {
                tile.note = old->note;
            }
        }
    }
    m_pageTiles = std::move(tiles);
}

void TaskManager::fillCores(std::vector<Tile> &tiles) const
{
    const QStringList cores = devices(u"cpu"_s, u"usage"_s);
    // On a large deck, several share a key if that makes all of them fit above the graph.
    constexpr qsizetype Most = 4;
    const qsizetype room = std::max(m_columns * (m_rows - 1) - int(tiles.size()), 1);
    const qsizetype needed = (cores.size() + room - 1) / room;
    const qsizetype together = m_isLarge && needed <= Most ? std::max<qsizetype>(needed, 1) : 1;
    for (qsizetype i = 0; i < cores.size(); i += together) {
        const qsizetype end = std::min(i + together, cores.size());
        QStringList sensors;
        for (qsizetype core = i; core < end; ++core) {
            sensors.append("cpu/"_L1 + cores[core] + "/usage"_L1);
        }
        const QString label = end - i > 1 ? i18nc("parts of a processor, on a key", "Cores %1–%2", i + 1, end) : i18nc("part of a processor, on a key", "Core %1", i + 1);
        tiles.push_back(makeTile(sensors.first(), label, CpuColor, sensors, end - i > 1 ? Look::Cores : Look::Graph));
    }
}

void TaskManager::fillGpus(std::vector<Tile> &tiles) const
{
    for (const QString &card : devices(u"gpu"_s, u"usage"_s)) {
        const QString path = "gpu/"_L1 + card + u'/';
        const auto add = [&](QLatin1StringView sensor, const QString &label, const QString &color, Look look = Look::Graph) {
            if (has(path + sensor)) {
                tiles.push_back(makeTile(path + sensor, label, color, {path + sensor}, look));
            }
        };
        endRow(tiles);
        add("name"_L1, i18nc("graphics card, short", "GPU"), GpuColor, Look::Text);
        add("usage"_L1, i18nc("load, on a key", "Load"), GpuColor);
        add("usedVram"_L1, i18nc("memory of a graphics card, on a key", "VRAM"), MemoryColor);
        add("temperature"_L1, i18nc("on a key", "Temperature"), HeatColor);
        add("power"_L1, i18nc("electricity, on a key", "Power"), u"#fdbc4b"_s);
        add("coreFrequency"_L1, i18nc("speed of the graphics card, on a key", "Clock"), CpuColor);
        add("memoryFrequency"_L1, i18nc("speed of the memory of a graphics card, on a key", "VRAM clock"), CpuColor);
    }
}

void TaskManager::fillDisks(std::vector<Tile> &tiles) const
{
    tiles.push_back(makeTile(u"disk/all/read"_s, i18nc("speed of reading, on a key", "Read"), DiskColor, {u"disk/all/read"_s}));
    tiles.push_back(makeTile(u"disk/all/write"_s, i18nc("speed of writing, on a key", "Write"), DiskColor, {u"disk/all/write"_s}));
    const QStringList volumes = devices(u"disk"_s, u"used"_s);
    for (const QString &volume : volumes) {
        const QString path = "disk/"_L1 + volume;
        const QString place = mountPointOf(volume);
        const QString label = place == "/"_L1 ? i18nc("the drive with the system, on a key", "System") : place.section(u'/', -1);
        tiles.push_back(makeTile(path, shortened(label.isEmpty() ? volume : label), DiskColor, {path + "/used"_L1, path + "/total"_L1}, Look::Level));
    }
    // The one with the system first, then by name.
    std::stable_sort(tiles.begin() + 2, tiles.end(), [](const Tile &a, const Tile &b) {
        const QString system = i18nc("the drive with the system, on a key", "System");
        return std::pair(a.label != system, a.label) < std::pair(b.label != system, b.label);
    });
    endRow(tiles);
    for (const QString &drive : devices(u"disk"_s, u"read"_s)) {
        if (!volumes.contains(drive)) {
            const QString path = "disk/"_L1 + drive;
            Tile tile = makeTile(path, shortened(modelOf(drive)), DiskColor, {path + "/read"_L1, path + "/write"_L1});
            tile.temperature = temperatureFileOf(drive);
            if (tile.temperature.isEmpty()) {
                tile.note = sizeOf(drive);
            }
            tiles.push_back(std::move(tile));
        }
    }
}

void TaskManager::start()
{
    measurePrograms();
    m_tileTimer.start();
    m_programTimer.start();
    findSensors();
    m_queryTimer.start();
    // The first measurement has nothing to compare with, so the load comes with the second.
    QTimer::singleShot(500ms, this, [this] {
        measure(m_tiles);
        measure(m_stripTiles);
        measurePrograms();
        publish();
    });
    publish();
}

void TaskManager::measure(std::vector<Tile> &tiles)
{
    for (Tile &tile : tiles) {
        double sum = 0;
        bool known = false;
        for (const auto &sensor : tile.sensors) {
            bool isNumber = false;
            const double value = sensor->value().toDouble(&isNumber);
            if (isNumber && sensor->status() == KSysGuard::Sensor::Status::Ready) {
                sum += value;
                known = true;
            }
            if (tile.look == Look::Level) {
                break; // the other one is the total
            }
        }
        known ? append(tile.history, sum, StripLength) : tile.history.clear();
        if (QFile file(tile.temperature); !tile.temperature.isEmpty()) {
            bool isNumber = false;
            const double degrees = file.open(QFile::ReadOnly) ? file.readAll().trimmed().toDouble(&isNumber) / 1000 : 0;
            tile.note = isNumber ? format(degrees, KSysGuard::UnitCelsius) : QString();
        }
    }
}

void TaskManager::measurePrograms()
{
    m_programs.update();
    QHash<QString, Past> pasts;
    for (const Programs::Program &program : m_programs.all()) {
        Past past = m_past.take(program.id);
        append(past.cpu, program.cpu, KeyLength);
        append(past.memory, program.memory, KeyLength);
        append(past.disk, program.disk, KeyLength);
        append(past.gpu, program.gpu, KeyLength);
        append(past.gpuMemory, program.gpuMemory, KeyLength);
        pasts.insert(program.id, std::move(past));
    }
    m_past = std::move(pasts); // without those that ended
    if (!m_programs.find(m_selected)) {
        m_selected.clear(); // it has ended
    }
}

void TaskManager::publish()
{
    const Programs::Program *program = m_programs.find(m_selected);
    Q_EMIT changed(program ? details(*program) : m_page == Page::Overview ? overview() : page());
}

ViewKey TaskManager::draw(const Tile &tile)
{
    if (tile.id.isEmpty()) {
        return {};
    }
    const KSysGuard::Sensor &sensor = *tile.sensors.front();
    const KSysGuard::Unit unit = sensor.unit();
    const bool known = !tile.history.isEmpty();
    if (tile.look == Look::Cores) {
        const double height = 70.0 / double(tile.sensors.size());
        QString bars;
        QStringList values;
        double top = 25;
        for (const auto &core : tile.sensors) {
            const double part = core->value().toDouble() / 100;
            values.append(percent(part));
            if (tile.sensors.size() == 2) {
                bars += line(values.last(), top + 19, 18, true);
            }
            bars += KeyArt::bar(top + height - 11, part, tile.color);
            top += height;
        }
        return {tile.id, key(line(tile.label, 18, 14) + bars), tile.label + u' ' + values.join(u", "_s)};
    }
    if (tile.look == Look::Level) {
        const double total = tile.sensors.back()->value().toDouble();
        const double part = known && total > 0 ? std::clamp(tile.history.last() / total, 0.0, 1.0) : 0;
        const QString value = known && total > 0 ? percent(part) : u"–"_s;
        const QString left = known && total > 0 ? i18nc("space on a drive, on a key", "%1 free", format(total - tile.history.last(), unit)) : QString();
        const QString bar = KeyArt::bar(62, part, part > 0.9 ? HeatColor : tile.color);
        return {tile.id, key(line(tile.label, 20, 15) + line(value, 52, 28, true) + bar + line(left, 87, 13)), tile.label + u' ' + value};
    }
    if (tile.look == Look::Text && !known) { // such as the name of a graphics card
        static const QRegularExpression maker(u"^(NVIDIA|AMD|Intel)( Corporation)? "_s);
        const QString text = sensor.value().toString().remove(maker);
        const qsizetype middle = text.lastIndexOf(u' ', text.size() * 2 / 3);
        const QString lines = middle > 0 ? line(text.first(middle), 54, 16, true) + line(text.sliced(middle + 1), 76, 16, true) : line(text, 60, 18, true);
        return {tile.id, key(line(tile.label, 24, 15) + lines, tile.color, 0.25), tile.label + u' ' + text};
    }
    const QString value = known ? format(tile.history.last(), unit) : u"–"_s;
    double top = 100; // percent and degrees
    QString note = tile.note;
    if (known && unit != KSysGuard::UnitPercent && unit != KSysGuard::UnitCelsius) {
        if (sensor.maximum() > 0) {
            top = sensor.maximum();
            if (unit == KSysGuard::UnitByte) {
                note = i18nc("on a key, below how much of it is used", "of %1", format(top, unit));
            }
        } else {
            // Little should look like little.
            const double least = unit == KSysGuard::UnitWatt ? 100 : unit == KSysGuard::UnitMegaHertz ? 4000 : 1024.0 * 1024.0;
            top = std::max(highest(recent(tile.history)), least);
        }
    }
    return {tile.id, graph(tile.label, value, tile.look == Look::Graph ? tile.history : QList<double>(), top, tile.color, note), tile.label + u' ' + value};
}

QList<ViewKey> TaskManager::overview()
{
    QList<ViewKey> keys;
    for (const Tile &tile : m_tiles) {
        keys.append(draw(tile));
    }
    const QString order = m_byMemory ? i18nc("RAM, short", "Memory") : i18nc("processor, short", "CPU");
    keys.append({u"sort"_s, key(line(i18nc("the order of a list, on a key", "Sort by"), 40, 15) + line(order, 66, 22, true)), i18n("Sorted by %1", order)});
    addPrograms(keys, m_byMemory ? Resource::Memory : Resource::Cpu);
    return keys;
}

QList<ViewKey> TaskManager::page()
{
    QList<ViewKey> keys;
    for (const Tile &tile : m_pageTiles) {
        keys.append(draw(tile));
    }
    switch (m_page) {
    case Page::Memory:
        addPrograms(keys, Resource::Memory, 1);
        addStrips(keys, {stripOf(u"memory"_s)});
        break;
    case Page::Gpu:
        addPrograms(keys, Resource::Gpu, 1);
        addStrips(keys, {stripOf(u"gpu"_s)});
        break;
    case Page::Disk:
        addPrograms(keys, Resource::Disk, 1);
        addStrips(keys, {stripOf(u"disk"_s)});
        break;
    // Nothing tells about programs and the network, and the first page has those with most load.
    case Page::Cpu:
        addStrips(keys, {stripOf(u"cpu"_s)}); // unless there are too many cores
        break;
    case Page::Network:
        addStrips(keys, {stripOf(u"download"_s), stripOf(u"upload"_s)});
        break;
    case Page::Overview:
        break;
    }
    return keys;
}

namespace
{
double amountOf(const Programs::Program &program, int resource)
{
    const std::array amounts{program.cpu, program.memory, program.gpuMemory, program.disk};
    return amounts.at(resource);
}
}

KeyArt::Strip TaskManager::stripOf(const QString &id) const
{
    auto tile = std::ranges::find(m_tiles, id, &Tile::id);
    if (tile == m_tiles.end()) {
        tile = std::ranges::find(m_stripTiles, id, &Tile::id);
        if (tile == m_stripTiles.end()) {
            return {}; // small decks do not show it
        }
    }
    const KSysGuard::Unit unit = tile->sensors.front()->unit();
    const double most = highest(tile->history);
    const double top = unit == KSysGuard::UnitPercent ? 100 : std::max(most, 1024.0 * 1024.0); // little should look like little
    const bool known = !tile->history.isEmpty();
    return {tile->label, known ? format(tile->history.last(), unit) : u"–"_s, known ? peak(format(most, unit)) : QString(), tile->color, scaled(tile->history, top), StripLength};
}

void TaskManager::addStrips(QList<ViewKey> &keys, const QList<KeyArt::Strip> &strips) const
{
    const qsizetype start = (m_rows - strips.size()) * m_columns;
    if (!m_isLarge || keys.size() > start) {
        return;
    }
    keys.resize(start);
    for (qsizetype i = 0; i < strips.size(); ++i) {
        const QStringList pictures = KeyArt::strip(strips[i], m_columns);
        for (const QString &picture : pictures) {
            keys.append({u"strip:%1"_s.arg(i), picture, strips[i].label + u' ' + strips[i].value});
        }
    }
}

void TaskManager::addPrograms(QList<ViewKey> &keys, Resource resource, int below) const
{
    keys.resize(std::max<qsizetype>(keys.size(), FirstProgram));
    endRow(keys);
    const qsizetype start = keys.size();
    // Either above what follows, or as many as can be scrolled to in a moment.
    const qsizetype above = m_isLarge && below > 0 ? (m_rows - below) * m_columns - start : 0;
    const qsizetype all = m_columns * m_rows * (m_isLarge ? 2 : 3) - start;
    const qsizetype room = above > 0 ? above : std::max<qsizetype>(all, m_columns);
    QList<Programs::Program> programs = m_programs.all();
    if (resource == Resource::Gpu || resource == Resource::Disk) {
        programs.removeIf([resource](const Programs::Program &program) {
            return amountOf(program, int(resource)) <= 0;
        });
    }
    const auto shown = programs.begin() + std::min(programs.size(), room);
    std::ranges::partial_sort(programs, shown, [resource](const Programs::Program &a, const Programs::Program &b) {
        const auto rank = [resource](const Programs::Program &program) {
            // Equal ones keep their places instead of jumping around.
            return std::tuple(-amountOf(program, int(resource)), resource == Resource::Memory ? 0.0 : -program.memory, program.id);
        };
        return rank(a) < rank(b);
    });
    for (auto program = programs.begin(); program != shown; ++program) {
        keys.append({ProgramPrefix + program->id, drawProgram(*program, resource), program->name});
    }
}

QString TaskManager::drawProgram(const Programs::Program &program, Resource resource) const
{
    // A quarter of the computer is a lot for one program.
    double part = program.cpu;
    QString value;
    QString color = CpuColor;
    switch (resource) {
    case Resource::Cpu:
        value = percent(program.cpu);
        break;
    case Resource::Memory:
        part = program.memory / std::max(m_programs.totalMemory(), 1.0);
        value = format(program.memory, KSysGuard::UnitByte);
        color = MemoryColor;
        break;
    case Resource::Gpu:
        part = program.gpu;
        value = format(program.gpuMemory, KSysGuard::UnitByte);
        color = GpuColor;
        break;
    case Resource::Disk:
        part = program.disk / (100 * 1024 * 1024);
        value = format(program.disk, KSysGuard::UnitByteRate);
        color = DiskColor;
        break;
    }
    return key(picture(KeyArt::iconData(program.icon, u"tabler-settings"_s), 6, 38) + line(value, 65, 19, true) + line(program.name, 85, 14), color, std::min(part * 4, 1.0) * 0.55);
}

QList<ViewKey> TaskManager::details(const Programs::Program &program)
{
    QList<ViewKey> keys;
    keys.append({u"name"_s, key(picture(KeyArt::iconData(program.icon, u"tabler-settings"_s), 8, 52) + line(program.name, 82, 15, true)), program.name});
    const Past past = m_past.value(program.id);
    const KeyArt::Strip cpu{i18nc("processor, short", "CPU"), percent(program.cpu), peak(percent(highest(past.cpu))), CpuColor, scaled(past.cpu, std::max(highest(past.cpu), 0.1)), KeyLength};
    const KeyArt::Strip memory{i18nc("RAM, short", "Memory"), format(program.memory, KSysGuard::UnitByte), peak(format(highest(past.memory), KSysGuard::UnitByte)), MemoryColor, scaled(past.memory, highest(past.memory) * 1.25), KeyLength};
    keys.append({u"program-cpu"_s, SystemActions::draw({cpu.label, cpu.value, cpu.history, cpu.color, {}}), cpu.label});
    keys.append({u"program-memory"_s, SystemActions::draw({memory.label, memory.value, memory.history, memory.color, {}}), memory.label});
    keys.append({u"processes"_s, key(line(i18nc("parts of a program, on a key", "Processes"), 36, 15) + line(QLocale().toString(program.processes.size()), 68, 28, true)), i18n("Processes")});
    // Apart from each other, so that nobody kills an app by pressing twice. Not at the end of a row,
    // where small decks have the key that leads to more.
    const bool mayEnd = Programs::mayEnd(program);
    keys.append(mayEnd && m_asked ? ViewKey{u"kill"_s, key(line(i18nc("end an app at once, on a key", "Force"), 45, 20, true) + line(i18nc("end an app at once, on a key", "to quit"), 67, 16), u"#da4453"_s, 0.75), i18n("Force to quit")} : ViewKey{});
    if (mayEnd) {
        keys.append({u"end"_s, key(m_asked ? line(i18nc("an app was asked to end, on a key", "Quitting…"), 54, 18, true) : line(i18nc("end an app, on a key", "Quit"), 45, 22, true) + line(i18nc("end an app, on a key", "app"), 67, 16), u"#da4453"_s, m_asked ? 0.2 : 0.45), i18n("Quit App")});
    }
    // Below the processor.
    constexpr int Column = 1;
    qsizetype next = 6;
    while (next % m_columns != Column) {
        ++next;
    }
    keys.resize(next);
    keys.append({u"program-disk"_s, graph(i18nc("storage, short", "Disk"), format(program.disk, KSysGuard::UnitByteRate), past.disk, std::max(highest(past.disk), 1024.0 * 1024.0), DiskColor), i18nc("storage, short", "Disk")});
    if (highest(past.gpuMemory) > 0) {
        keys.append({u"program-gpu"_s, graph(i18nc("graphics card, short", "GPU"), percent(program.gpu), past.gpu, std::max(highest(past.gpu), 0.1), GpuColor), i18nc("graphics card, short", "GPU")});
        keys.append({u"program-vram"_s, graph(i18nc("memory of a graphics card, on a key", "VRAM"), format(program.gpuMemory, KSysGuard::UnitByte), past.gpuMemory, highest(past.gpuMemory) * 1.25, MemoryColor), i18nc("memory of a graphics card, on a key", "VRAM")});
    }
    addStrips(keys, {cpu, memory});
    return keys;
}

void TaskManager::press(const QString &key)
{
    if (!m_selected.isEmpty()) {
        // Whoever pressed a program twice does not mean to end it.
        const bool ends = (key == "end"_L1 && !m_asked && m_opened.hasExpired(600)) || (key == "kill"_L1 && m_asked);
        if (!ends) {
            return;
        }
        const bool ok = m_programs.end(m_selected, key == "kill"_L1);
        m_asked = m_asked || ok;
        Q_EMIT ended(ok);
    } else if (key.startsWith(ProgramPrefix)) {
        m_selected = key.sliced(ProgramPrefix.size());
        m_asked = false;
        m_opened.start();
    } else if (m_page != Page::Overview) {
        return;
    } else if (key == "sort"_L1) {
        m_byMemory = !m_byMemory;
    } else if (key == "cpu"_L1 || key == "temperature"_L1) {
        open(Page::Cpu);
    } else if (key == "memory"_L1) {
        open(Page::Memory);
    } else if (key == "gpu"_L1) {
        open(Page::Gpu);
    } else if (key == "disk"_L1) {
        open(Page::Disk);
    } else if (key == "network"_L1) {
        open(Page::Network);
    } else {
        return;
    }
    publish();
}

bool TaskManager::back()
{
    if (!m_selected.isEmpty()) {
        m_selected.clear();
    } else if (m_page != Page::Overview) {
        m_page = Page::Overview;
        m_pageTiles.clear();
    } else {
        return false;
    }
    publish();
    return true;
}
