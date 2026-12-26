// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/taskmanager.h"

#include "core/imageloader.h"
#include "kde/systemactions.h"

#include <KLocalizedString>

#include <formatter/Formatter.h>
#include <sensors/Sensor.h>
#include <sensors/SensorQuery.h>

#include <QBuffer>
#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QIcon>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr int HistoryLength = 60;
constexpr double KeySize = 96;
constexpr QLatin1StringView ProgramPrefix{"program:"};
const QString CpuColor = u"#3daee9"_s;
const QString MemoryColor = u"#9b59b6"_s;
const QString GpuColor = u"#27ae60"_s;
const QString DiskColor = u"#f67400"_s;
const QString NetworkColor = u"#1abc9c"_s;
const QString HeatColor = u"#da4453"_s;

void append(QList<double> &history, double value)
{
    history.append(value);
    if (history.size() > HistoryLength) {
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

/** A line of text in the middle of the key. What does not fit becomes smaller, and is cut off in the end. */
QString line(const QString &text, double baseline, double size, bool bold = false)
{
    constexpr double Width = KeySize - 8;
    QFont font = QGuiApplication::font();
    font.setBold(bold);
    font.setPixelSize(100);
    const QFontMetricsF metrics(font);
    const double wanted = metrics.horizontalAdvance(text) / 100;
    const double fitting = std::clamp(Width / std::max(wanted, 0.01), size * 0.8, size);
    const QString shown = metrics.elidedText(text, Qt::ElideRight, Width / fitting * 100);
    return uR"(<text x="48" y="%1" font-size="%2" font-weight="%3">%4</text>)"_s.arg(baseline).arg(fitting, 0, 'f', 1).arg(bold ? u"bold"_s : u"normal"_s, shown.toHtmlEscaped());
}

/** A key with @p color over the black, as strong as @p strength from 0 to 1. */
QString key(const QString &content, const QString &color = u"#000000"_s, double strength = 0)
{
    return uR"(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 96 96"><rect width="96" height="96"/><rect width="96" height="96" fill="%1" fill-opacity="%2"/><g fill="white" text-anchor="middle" font-family="%3">)"_s
               .arg(color)
               .arg(strength, 0, 'f', 2)
               .arg(QGuiApplication::font().family().toHtmlEscaped())
        + content + "</g></svg>"_L1;
}

QString picture(const QString &data, double y, double size)
{
    return data.isEmpty() ? QString() : uR"(<image x="%1" y="%2" width="%3" height="%3" xlink:href="%4"/>)"_s.arg((KeySize - size) / 2).arg(y).arg(size).arg(data);
}

/** Shortens names of devices, which can be very long. */
QString shortened(const QString &text)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(12);
    return QFontMetricsF(font).elidedText(text, Qt::ElideRight, KeySize - 10);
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

QString graph(const QString &label, const QString &value, const QList<double> &history, double top, const QString &color, const QString &note = {})
{
    SystemActions::Graph graph{label, value, {}, color, note};
    for (const double one : history) {
        graph.history.append(std::clamp(one / std::max(top, 1e-9), 0.0, 1.0));
    }
    return SystemActions::draw(graph);
}
}

TaskManager::Tile::Tile() = default;
TaskManager::Tile::Tile(Tile &&) noexcept = default;
TaskManager::Tile &TaskManager::Tile::operator=(Tile &&) noexcept = default;
TaskManager::Tile::~Tile() = default;

TaskManager::TaskManager(int columns, QObject *parent)
    : QObject(parent)
    , m_columns(columns)
{
    m_tiles.push_back(makeTile(u"cpu"_s, i18nc("processor, short", "CPU"), CpuColor, {u"cpu/all/usage"_s}));
    m_tiles.push_back(makeTile(u"temperature"_s, i18nc("temperature of the processor, short", "CPU temp."), HeatColor, {u"cpu/all/averageTemperature"_s}));
    m_tiles.push_back(makeTile(u"memory"_s, i18nc("RAM, short", "Memory"), MemoryColor, {u"memory/physical/usedPercent"_s}));
    m_tiles.push_back(makeTile(u"gpu"_s, i18nc("graphics card, short", "GPU"), GpuColor, {u"gpu/all/usage"_s}));
    m_tiles.push_back(makeTile(u"disk"_s, i18nc("storage, short", "Disk"), DiskColor, {u"disk/all/read"_s, u"disk/all/write"_s}));
    m_tiles.push_back(makeTile(u"network"_s, i18nc("short", "Network"), NetworkColor, {u"network/all/download"_s, u"network/all/upload"_s}));

    m_tileTimer.setInterval(1s);
    connect(&m_tileTimer, &QTimer::timeout, this, [this] {
        measure(m_tiles);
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
        const QStringList cores = devices(u"cpu"_s, u"usage"_s);
        for (qsizetype i = 0; i < cores.size(); ++i) {
            add("cpu/"_L1 + cores[i] + "/usage"_L1, i18nc("part of a processor, on a key", "Core %1", i + 1), CpuColor);
        }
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
        tiles.resize(FirstProgram);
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

void TaskManager::fillGpus(std::vector<Tile> &tiles) const
{
    for (const QString &card : devices(u"gpu"_s, u"usage"_s)) {
        const QString path = "gpu/"_L1 + card + u'/';
        const auto add = [&](QLatin1StringView sensor, const QString &label, const QString &color, Look look = Look::Graph) {
            if (has(path + sensor)) {
                tiles.push_back(makeTile(path + sensor, label, color, {path + sensor}, look));
            }
        };
        if (!tiles.empty()) {
            tiles.resize((tiles.size() / 8 + 1) * 8 - 1); // the next card gets a row of its own on a Stream Deck XL
        }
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
    if (tiles.size() < FirstProgram) {
        tiles.resize(FirstProgram);
    }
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
        known ? append(tile.history, sum) : tile.history.clear();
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
    if (const Programs::Program *program = m_programs.find(m_selected)) {
        append(m_cpuHistory, program->cpu);
        append(m_memoryHistory, program->memory);
        append(m_diskHistory, program->disk);
        append(m_gpuHistory, program->gpu);
        append(m_gpuMemoryHistory, program->gpuMemory);
    } else {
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
    if (tile.look == Look::Level) {
        const double total = tile.sensors.back()->value().toDouble();
        const double part = known && total > 0 ? std::clamp(tile.history.last() / total, 0.0, 1.0) : 0;
        const QString value = known && total > 0 ? percent(part) : u"–"_s;
        const QString left = known && total > 0 ? i18nc("space on a drive, on a key", "%1 free", format(total - tile.history.last(), unit)) : QString();
        const QString bar = uR"(<rect x="10" y="62" width="76" height="8" rx="4" fill-opacity="0.2"/><rect x="10" y="62" width="%1" height="8" rx="4" fill="%2"/>)"_s.arg(76 * part, 0, 'f', 1).arg(part > 0.9 ? HeatColor : tile.color);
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
            top = std::max(*std::ranges::max_element(tile.history), least);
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
        addPrograms(keys, Resource::Memory);
        break;
    case Page::Gpu:
        addPrograms(keys, Resource::Gpu);
        break;
    case Page::Disk:
        addPrograms(keys, Resource::Disk);
        break;
    default: // nothing tells about programs and the network, and the first page has those with most load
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

void TaskManager::addPrograms(QList<ViewKey> &keys, Resource resource)
{
    // On a Stream Deck XL, they begin with a new row.
    const qsizetype start = std::max<qsizetype>((keys.size() + 8) / 8 * 8 - 1, FirstProgram);
    const qsizetype room = std::clamp<qsizetype>(FirstProgram + ProgramCount - start, 8, ProgramCount);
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
    if (shown != programs.begin()) {
        keys.resize(start);
    }
    for (auto program = programs.begin(); program != shown; ++program) {
        keys.append({ProgramPrefix + program->id, drawProgram(*program, resource), program->name});
    }
}

QString TaskManager::drawProgram(const Programs::Program &program, Resource resource)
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
    return key(picture(iconOf(program.icon), 6, 38) + line(value, 65, 19, true) + line(program.name, 85, 14), color, std::min(part * 4, 1.0) * 0.55);
}

QList<ViewKey> TaskManager::details(const Programs::Program &program)
{
    QList<ViewKey> keys;
    keys.append({u"name"_s, key(picture(iconOf(program.icon), 8, 52) + line(program.name, 82, 15, true)), program.name});
    const double most = m_cpuHistory.isEmpty() ? 0 : *std::ranges::max_element(m_cpuHistory);
    keys.append({u"program-cpu"_s, graph(i18nc("processor, short", "CPU"), percent(program.cpu), m_cpuHistory, std::max(most, 0.1), CpuColor), i18nc("processor, short", "CPU")});
    const double largest = m_memoryHistory.isEmpty() ? 0 : *std::ranges::max_element(m_memoryHistory);
    keys.append({u"program-memory"_s, graph(i18nc("RAM, short", "Memory"), format(program.memory, KSysGuard::UnitByte), m_memoryHistory, largest * 1.25, MemoryColor), i18nc("RAM, short", "Memory")});
    keys.append({u"processes"_s, key(line(i18nc("parts of a program, on a key", "Processes"), 36, 15) + line(QLocale().toString(program.processes.size()), 68, 28, true)), i18n("Processes")});
    // Apart from each other, so that nobody kills an app by pressing twice. Not at the end of a row,
    // where small decks have the key that leads to more.
    const bool mayEnd = Programs::mayEnd(program);
    keys.append(mayEnd && m_asked ? ViewKey{u"kill"_s, key(line(i18nc("end an app at once, on a key", "Force"), 45, 20, true) + line(i18nc("end an app at once, on a key", "to quit"), 67, 16), u"#da4453"_s, 0.75), i18n("Force to quit")} : ViewKey{});
    if (mayEnd) {
        keys.append({u"end"_s, key(m_asked ? line(i18nc("an app was asked to end, on a key", "Quitting…"), 54, 18, true) : line(i18nc("end an app, on a key", "Quit"), 45, 22, true) + line(i18nc("end an app, on a key", "app"), 67, 16), u"#da4453"_s, m_asked ? 0.2 : 0.45), i18n("Quit App")});
    }
    // Below the processor, which is the third key with the one that leads back.
    constexpr int Column = 2;
    qsizetype next = 6;
    while (m_columns > Column && (next + 1) % m_columns != Column) {
        ++next;
    }
    keys.resize(next);
    const auto highest = [](const QList<double> &history) {
        return history.isEmpty() ? 0 : *std::ranges::max_element(history);
    };
    keys.append({u"program-disk"_s, graph(i18nc("storage, short", "Disk"), format(program.disk, KSysGuard::UnitByteRate), m_diskHistory, std::max(highest(m_diskHistory), 1024.0 * 1024.0), DiskColor), i18nc("storage, short", "Disk")});
    if (highest(m_gpuMemoryHistory) > 0) {
        keys.append({u"program-gpu"_s, graph(i18nc("graphics card, short", "GPU"), percent(program.gpu), m_gpuHistory, std::max(highest(m_gpuHistory), 0.1), GpuColor), i18nc("graphics card, short", "GPU")});
        keys.append({u"program-vram"_s, graph(i18nc("memory of a graphics card, on a key", "VRAM"), format(program.gpuMemory, KSysGuard::UnitByte), m_gpuMemoryHistory, highest(m_gpuMemoryHistory) * 1.25, MemoryColor), i18nc("memory of a graphics card, on a key", "VRAM")});
    }
    return keys;
}

QString TaskManager::iconOf(const QString &name)
{
    const auto known = m_icons.constFind(name);
    if (known != m_icons.cend()) {
        return *known;
    }
    const QIcon icon = QFileInfo(name).isAbsolute() ? QIcon(name) : QIcon::fromTheme(name);
    QByteArray data;
    QBuffer buffer(&data);
    QImage image = icon.pixmap(QSize(104, 104), 1.0).toImage();
    if (image.isNull()) {
        image = ImageLoader::load(u"icon:tabler-settings"_s, 104); // for parts of the system
    }
    const QString address = image.isNull() || !image.save(&buffer, "PNG") ? QString() : "data:image/png;base64,"_L1 + QString::fromLatin1(data.toBase64());
    return *m_icons.insert(name, address);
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
        for (QList<double> *history : {&m_cpuHistory, &m_memoryHistory, &m_diskHistory, &m_gpuHistory, &m_gpuMemoryHistory}) {
            history->clear();
        }
        if (const Programs::Program *program = m_programs.find(m_selected)) {
            m_cpuHistory.append(program->cpu);
            m_memoryHistory.append(program->memory);
            m_diskHistory.append(program->disk);
            m_gpuHistory.append(program->gpu);
            m_gpuMemoryHistory.append(program->gpuMemory);
        }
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
