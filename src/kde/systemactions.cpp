// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/systemactions.h"

#include "kde/taskmanager.h"

#include <KIO/ApplicationLauncherJob>
#include <KLocalizedString>
#include <KService>

#include <formatter/Formatter.h>
#include <sensors/Sensor.h>

#include <QFontMetricsF>
#include <QGuiApplication>

#include <algorithm>
#include <chrono>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
constexpr int HistoryLength = 60;
constexpr double KeySize = 96;

QString sensorOf(const QJsonObject &settings)
{
    return settings["sensor"_L1].toString(SystemActions::DefaultSensor);
}

QString labelFor(const KSysGuard::Sensor &sensor)
{
    // The names of sensors are too long for a key or, without their group, too vague.
    const QString id = sensor.sensorId();
    if (id.startsWith("cpu/"_L1)) {
        return i18nc("processor, short", "CPU");
    } else if (id.startsWith("gpu/"_L1)) {
        return i18nc("graphics card, short", "GPU");
    } else if (id.startsWith("memory/"_L1)) {
        return i18nc("RAM, short", "Memory");
    } else if (id.startsWith("disk/"_L1)) {
        return i18nc("storage, short", "Disk");
    }
    return sensor.shortName();
}

QString format(const KSysGuard::Sensor &sensor)
{
    if (sensor.status() != KSysGuard::Sensor::Status::Ready || !sensor.value().isValid()) {
        return u"–"_s;
    }
    bool isNumber = false;
    const double value = sensor.value().toDouble(&isNumber);
    if (!isNumber) {
        return sensor.formattedValue();
    }
    const KSysGuard::Unit unit = sensor.unit();
    const bool whole = unit == KSysGuard::UnitPercent || unit == KSysGuard::UnitCelsius || value / KSysGuard::Formatter::scaleDownFactor(value, unit) >= 99.95;
    // Without the invisible space that the text has before the unit; some fonts have no glyph for it.
    return KSysGuard::Formatter::formatValue(sensor.value(), unit, KSysGuard::MetricPrefixAutoAdjust, KSysGuard::FormatOptionShowNull, whole ? 0 : -1).remove(QChar(0x200b));
}

/** The value at the top of the graph. */
double topOf(const KSysGuard::Sensor &sensor, const QList<double> &history)
{
    if (sensor.maximum() > sensor.minimum()) {
        return sensor.maximum();
    }
    if (sensor.unit() == KSysGuard::UnitCelsius) {
        return 100;
    }
    // Little should look like little, for example on an idle network.
    const double least = sensor.unit() == KSysGuard::UnitByteRate ? 100 * 1024 : 1e-9;
    return history.isEmpty() ? least : std::max(*std::ranges::max_element(history), least);
}

/** Text in the middle of the key, as large as fits. */
QString drawText(const QString &text, double baseline, double size, bool bold)
{
    QFont font = QGuiApplication::font();
    font.setPixelSize(100);
    font.setBold(bold);
    const double width = QFontMetricsF(font).horizontalAdvance(text) / 100;
    size = std::min(size, (KeySize - 10) / std::max(width, 0.01));
    return uR"(<text x="48" y="%1" font-size="%2" font-weight="%3">%4</text>)"_s.arg(baseline).arg(size, 0, 'f', 1).arg(bold ? u"bold"_s : u"normal"_s, text.toHtmlEscaped());
}
}

SystemActions::Source::Source() = default;
SystemActions::Source::~Source() = default;

SystemActions::SystemActions(QObject *parent)
    : ActionBackend(parent)
{
    m_clock.setInterval(1s);
    connect(&m_clock, &QTimer::timeout, this, &SystemActions::measure);
    m_tidy.setSingleShot(true);
    m_tidy.setInterval(30s); // the graphs survive a look into a folder
    connect(&m_tidy, &QTimer::timeout, this, &SystemActions::removeUnused);
}

SystemActions::~SystemActions() = default;

QString SystemActions::id() const
{
    return u"kachel.system"_s;
}

QString SystemActions::category() const
{
    return i18nc("category of actions", "System");
}

QString SystemActions::categoryIcon() const
{
    return u"icon:tabler-gauge"_s;
}

QList<ActionDefinition> SystemActions::actions() const
{
    ActionDefinition action;
    action.uuid = Monitor;
    action.name = i18n("System Monitor");
    action.icon = u"icon:tabler-activity"_s;
    action.tooltip = i18n("Shows load, temperatures, network speed and more. Press to open the System Monitor app.");
    action.states = {StateDefinition{.image = action.icon}};

    ActionDefinition tasks;
    tasks.uuid = Tasks;
    tasks.name = i18n("Task Manager");
    tasks.icon = u"icon:tabler-device-desktop-analytics"_s;
    tasks.tooltip = i18n("Fills the deck with the load of the computer and the busiest programs. Press a program to see more or to quit it.");
    tasks.states = {StateDefinition{.image = tasks.icon}};
    tasks.opensView = true;
    return {action, tasks};
}

QUrl SystemActions::settingsComponent(const QString &action) const
{
    if (action == Tasks) {
        return {};
    }
    return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/SensorSettings.qml"_s);
}

QString SystemActions::draw(const Graph &graph)
{
    constexpr double Top = 30;
    QString svg = uR"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96"><rect width="96" height="96"/>)"_s;
    if (graph.history.size() > 1) {
        QString line;
        const double step = KeySize / (HistoryLength - 1);
        double x = KeySize - step * double(graph.history.size() - 1);
        const double start = x;
        for (const double value : graph.history) {
            line += u"%1,%2 "_s.arg(x, 0, 'f', 1).arg(KeySize - 1 - value * (KeySize - 1 - Top), 0, 'f', 1);
            x += step;
        }
        svg += uR"(<polygon points="%1,96 %2 96,96" fill="%3" fill-opacity="0.35"/><polyline points="%2" fill="none" stroke="%3" stroke-width="2" stroke-linejoin="round"/>)"_s.arg(
            QString::number(start, 'f', 1), line.trimmed(), graph.color.toHtmlEscaped());
    }
    svg += uR"(<g fill="white" text-anchor="middle" font-family="%1">)"_s.arg(QGuiApplication::font().family().toHtmlEscaped());
    svg += drawText(graph.label, 20, 15, false) + drawText(graph.value, graph.note.isEmpty() ? 60 : 54, 30, true);
    if (!graph.note.isEmpty()) {
        svg += drawText(graph.note, 78, 14, false);
    }
    return svg + "</g></svg>"_L1;
}

void SystemActions::appear(const ActionEvent &event)
{
    if (event.action == Tasks) {
        return;
    }
    refresh(event.context, m_keys[event.context] = {event.settings, {}});
    if (!m_clock.isActive()) {
        m_clock.start();
    }
}

void SystemActions::settingsEdited(const ActionEvent &event)
{
    if (const auto key = m_keys.find(event.context); key != m_keys.end()) {
        key->settings = event.settings;
        refresh(event.context, *key);
        m_tidy.start();
    }
}

void SystemActions::disappear(const ActionEvent &event)
{
    m_keys.remove(event.context);
    m_tidy.start();
}

void SystemActions::viewKeyDown(const QString &context, const QString &key)
{
    if (TaskManager *view = m_views.value(context)) {
        view->press(key);
    }
}

bool SystemActions::viewBack(const QString &context)
{
    TaskManager *view = m_views.value(context);
    return view && view->back();
}

void SystemActions::viewClosed(const QString &context)
{
    if (TaskManager *view = m_views.take(context)) {
        view->disconnect(this);
        view->deleteLater(); // may be what led here
    }
}

void SystemActions::keyDown(const ActionEvent &event)
{
    if (event.action == Tasks) {
        viewClosed(event.context);
        auto *view = new TaskManager(event.deck ? event.deck->columns() : 8, this);
        m_views.insert(event.context, view);
        connect(view, &TaskManager::changed, this, [this, context = event.context](const QList<ViewKey> &keys) {
            Q_EMIT viewRequested(context, keys);
        });
        view->start();
        return;
    }
    const KService::Ptr service = KService::serviceByDesktopName(u"org.kde.plasma-systemmonitor"_s);
    if (!service) {
        Q_EMIT feedbackRequested(event.context, false);
        return;
    }
    (new KIO::ApplicationLauncherJob(service))->start();
}

void SystemActions::measure()
{
    for (auto &[id, source] : m_sources) {
        bool isNumber = false;
        const double value = source.sensor->value().toDouble(&isNumber);
        if (isNumber && source.sensor->status() == KSysGuard::Sensor::Status::Ready) {
            source.history.append(value);
            if (source.history.size() > HistoryLength) {
                source.history.removeFirst();
            }
        } else {
            source.history.clear();
        }
    }
    for (auto key = m_keys.begin(); key != m_keys.end(); ++key) {
        refresh(key.key(), *key);
    }
}

void SystemActions::refresh(const QString &context, Key &key)
{
    const QString id = sensorOf(key.settings);
    Source &source = m_sources[id];
    if (!source.sensor) {
        source.sensor = std::make_unique<KSysGuard::Sensor>(id);
        // Do not wait for the clock to show the first value.
        connect(source.sensor.get(), &KSysGuard::Sensor::valueChanged, this, [this, id] {
            if (m_sources[id].history.isEmpty()) {
                measure();
            }
        });
    }
    const KSysGuard::Sensor &sensor = *source.sensor;

    Graph graph;
    graph.label = key.settings["label"_L1].toString();
    if (graph.label.isEmpty()) {
        graph.label = labelFor(sensor);
    }
    graph.value = format(sensor);
    graph.color = key.settings["color"_L1].toString(u"#3daee9"_s);
    if (key.settings["graph"_L1].toBool(true)) {
        const double bottom = std::min(sensor.minimum(), 0.0);
        const double range = topOf(sensor, source.history) - bottom;
        for (const double value : std::as_const(source.history)) {
            graph.history.append(std::clamp((value - bottom) / range, 0.0, 1.0));
        }
    }
    if (const QString image = draw(graph); image != key.image) {
        key.image = image;
        Q_EMIT imageRequested(context, image, -1);
    }
}

void SystemActions::removeUnused()
{
    std::erase_if(m_sources, [this](const auto &source) {
        return std::ranges::none_of(m_keys, [&source](const Key &key) {
            return sensorOf(key.settings) == source.first;
        });
    });
    if (m_keys.isEmpty()) {
        m_clock.stop();
    }
}
