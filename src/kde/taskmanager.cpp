// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/taskmanager.h"

#include "core/imageloader.h"
#include "kde/systemactions.h"

#include <KLocalizedString>

#include <formatter/Formatter.h>
#include <sensors/Sensor.h>

#include <QBuffer>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QIcon>

#include <algorithm>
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

QString graph(const QString &label, const QString &value, const QList<double> &history, double top, const QString &color)
{
    SystemActions::Graph graph{label, value, {}, color};
    for (const double one : history) {
        graph.history.append(std::clamp(one / std::max(top, 1e-9), 0.0, 1.0));
    }
    return SystemActions::draw(graph);
}
}

TaskManager::Tile::Tile() = default;
TaskManager::Tile::Tile(Tile &&) noexcept = default;
TaskManager::Tile::~Tile() = default;

TaskManager::TaskManager(QObject *parent)
    : QObject(parent)
{
    addTile(u"cpu"_s, i18nc("processor, short", "CPU"), CpuColor, {u"cpu/all/usage"_s});
    addTile(u"temperature"_s, i18nc("temperature of the processor, short", "CPU temp."), u"#da4453"_s, {u"cpu/all/averageTemperature"_s});
    addTile(u"memory"_s, i18nc("RAM, short", "Memory"), MemoryColor, {u"memory/physical/usedPercent"_s});
    addTile(u"gpu"_s, i18nc("graphics card, short", "GPU"), u"#27ae60"_s, {u"gpu/all/usage"_s});
    addTile(u"disk"_s, i18nc("storage, short", "Disk"), u"#f67400"_s, {u"disk/all/read"_s, u"disk/all/write"_s});
    addTile(u"network"_s, i18nc("short", "Network"), u"#1abc9c"_s, {u"network/all/download"_s, u"network/all/upload"_s});

    m_tileTimer.setInterval(1s);
    connect(&m_tileTimer, &QTimer::timeout, this, [this] {
        measureTiles();
        publish();
    });
    m_programTimer.setInterval(2s);
    connect(&m_programTimer, &QTimer::timeout, this, [this] {
        measurePrograms();
        publish();
    });
}

TaskManager::~TaskManager() = default;

void TaskManager::addTile(const QString &id, const QString &label, const QString &color, const QStringList &sensors)
{
    Tile tile;
    tile.id = id;
    tile.label = label;
    tile.color = color;
    for (const QString &sensor : sensors) {
        tile.sensors.push_back(std::make_unique<KSysGuard::Sensor>(sensor));
    }
    m_tiles.push_back(std::move(tile));
}

void TaskManager::start()
{
    measurePrograms();
    m_tileTimer.start();
    m_programTimer.start();
    // The first measurement has nothing to compare with, so the load comes with the second.
    QTimer::singleShot(500ms, this, [this] {
        measureTiles();
        measurePrograms();
        publish();
    });
    publish();
}

void TaskManager::measureTiles()
{
    for (Tile &tile : m_tiles) {
        double sum = 0;
        bool known = false;
        for (const auto &sensor : tile.sensors) {
            bool isNumber = false;
            const double value = sensor->value().toDouble(&isNumber);
            if (isNumber && sensor->status() == KSysGuard::Sensor::Status::Ready) {
                sum += value;
                known = true;
            }
        }
        known ? append(tile.history, sum) : tile.history.clear();
    }
}

void TaskManager::measurePrograms()
{
    m_programs.update();
    if (const Programs::Program *program = m_programs.find(m_selected)) {
        append(m_cpuHistory, program->cpu);
        append(m_memoryHistory, program->memory);
    } else {
        m_selected.clear(); // it has ended
    }
}

void TaskManager::publish()
{
    const Programs::Program *program = m_programs.find(m_selected);
    Q_EMIT changed(program ? details(*program) : overview());
}

ViewKey TaskManager::draw(const Tile &tile) const
{
    const KSysGuard::Unit unit = tile.sensors.front()->unit();
    const bool known = !tile.history.isEmpty();
    const QString value = known ? format(tile.history.last(), unit) : u"–"_s;
    double top = 100; // percent and degrees
    if (known && unit == KSysGuard::UnitByteRate) {
        top = std::max(*std::ranges::max_element(tile.history), 1024.0 * 1024.0); // little should look like little
    }
    return {tile.id, graph(tile.label, value, tile.history, top, tile.color), tile.label + u' ' + value};
}

QList<ViewKey> TaskManager::overview()
{
    QList<ViewKey> keys;
    for (const Tile &tile : m_tiles) {
        keys.append(draw(tile));
    }
    const QString order = m_byMemory ? i18nc("RAM, short", "Memory") : i18nc("processor, short", "CPU");
    keys.append({u"sort"_s, key(line(i18nc("the order of a list, on a key", "Sort by"), 40, 15) + line(order, 66, 22, true)), i18n("Sorted by %1", order)});

    QList<Programs::Program> programs = m_programs.all();
    const auto shown = programs.begin() + std::min<qsizetype>(programs.size(), ProgramCount);
    std::ranges::partial_sort(programs, shown, [this](const Programs::Program &a, const Programs::Program &b) {
        const auto rank = [this](const Programs::Program &program) {
            // Equal ones keep their places instead of jumping around.
            return m_byMemory ? std::tuple(-program.memory, 0.0, program.id) : std::tuple(-program.cpu, -program.memory, program.id);
        };
        return rank(a) < rank(b);
    });
    for (auto program = programs.begin(); program != shown; ++program) {
        keys.append({ProgramPrefix + program->id, drawProgram(*program), program->name});
    }
    return keys;
}

QString TaskManager::drawProgram(const Programs::Program &program)
{
    // A quarter of the computer is a lot for one program.
    const double part = m_byMemory ? program.memory / std::max(m_programs.totalMemory(), 1.0) : program.cpu;
    const QString value = m_byMemory ? format(program.memory, KSysGuard::UnitByte) : percent(program.cpu);
    return key(picture(iconOf(program.icon), 6, 38) + line(value, 65, 19, true) + line(program.name, 85, 14), m_byMemory ? MemoryColor : CpuColor, std::min(part * 4, 1.0) * 0.55);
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
    keys.append(ViewKey{});
    // Apart from each other, so that nobody kills an app by pressing twice.
    const bool mayEnd = Programs::mayEnd(program);
    keys.append(mayEnd && m_asked ? ViewKey{u"kill"_s, key(line(i18nc("end an app at once, on a key", "Force"), 45, 20, true) + line(i18nc("end an app at once, on a key", "to quit"), 67, 16), u"#da4453"_s, 0.75), i18n("Force to quit")} : ViewKey{});
    if (mayEnd) {
        keys.append({u"end"_s, key(m_asked ? line(i18nc("an app was asked to end, on a key", "Quitting…"), 54, 18, true) : line(i18nc("end an app, on a key", "Quit"), 45, 22, true) + line(i18nc("end an app, on a key", "app"), 67, 16), u"#da4453"_s, m_asked ? 0.2 : 0.45), i18n("Quit App")});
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
    if (key == "sort"_L1) {
        m_byMemory = !m_byMemory;
    } else if (key == "cpu"_L1 || key == "memory"_L1) {
        m_byMemory = key == "memory"_L1;
    } else if (key.startsWith(ProgramPrefix)) {
        m_selected = key.sliced(ProgramPrefix.size());
        m_asked = false;
        m_cpuHistory.clear();
        m_memoryHistory.clear();
        if (const Programs::Program *program = m_programs.find(m_selected)) {
            m_cpuHistory.append(program->cpu);
            m_memoryHistory.append(program->memory);
        }
    } else if ((key == "end"_L1 && !m_asked) || (key == "kill"_L1 && m_asked)) {
        const bool ok = m_programs.end(m_selected, key == "kill"_L1);
        m_asked = m_asked || ok;
        Q_EMIT ended(ok);
    } else {
        return;
    }
    publish();
}

bool TaskManager::back()
{
    if (m_selected.isEmpty()) {
        return false;
    }
    m_selected.clear();
    publish();
    return true;
}
