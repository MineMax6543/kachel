// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/timeractions.h"

#include <KLocalizedString>

#include <QDateTime>
#include <QFont>
#include <QGuiApplication>

#include <algorithm>
#include <chrono>
#include <numbers>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
qint64 lengthOf(const QJsonObject &settings)
{
    return qint64(std::clamp(settings["seconds"_L1].toInt(TimerActions::DefaultSeconds), 1, 24 * 60 * 60)) * 1000;
}

QString draw(const QString &text, double part, bool running)
{
    constexpr double Radius = 40;
    const double around = 2 * std::numbers::pi * Radius;
    const double size = text.size() > 5 ? 19 : text.size() > 4 ? 25 : 30;
    const QString color = running ? u"#3daee9"_s : u"#8a8f94"_s;
    return uR"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96"><rect width="96" height="96"/><g fill="none" stroke-width="6"><circle cx="48" cy="48" r="40" stroke="#33383d"/><circle cx="48" cy="48" r="40" stroke="%1" stroke-linecap="round" stroke-dasharray="%2 %3" transform="rotate(-90 48 48)"/></g><text x="48" y="%4" fill="white" text-anchor="middle" font-family="%5" font-size="%6" font-weight="bold">%7</text></svg>)svg"_s
        .arg(color)
        .arg(around * part, 0, 'f', 1)
        .arg(around + 10, 0, 'f', 1)
        .arg(48 + size * 0.35, 0, 'f', 1)
        .arg(QGuiApplication::font().family().toHtmlEscaped())
        .arg(size)
        .arg(text);
}
}

qint64 TimerActions::Countdown::remaining() const
{
    return end == 0 ? left : std::max<qint64>(end - QDateTime::currentMSecsSinceEpoch(), 0);
}

bool TimerActions::Countdown::isFresh() const
{
    return end == 0 && left == length;
}

TimerActions::TimerActions(QObject *parent)
    : ActionBackend(parent)
{
    m_tick.setInterval(200ms); // so that no second is skipped
    connect(&m_tick, &QTimer::timeout, this, &TimerActions::update);
    m_hold.setSingleShot(true);
    m_hold.setInterval(700ms);
    connect(&m_hold, &QTimer::timeout, this, [this] {
        if (const auto countdown = m_countdowns.find(m_held); countdown != m_countdowns.end()) {
            countdown->end = 0;
            countdown->left = countdown->length;
            show(m_held, *countdown);
        }
    });
}

QString TimerActions::id() const
{
    return u"kachel.time"_s;
}

QString TimerActions::category() const
{
    return i18nc("category of actions", "Time");
}

QString TimerActions::categoryIcon() const
{
    return u"icon:tabler-clock"_s;
}

QList<ActionDefinition> TimerActions::actions() const
{
    ActionDefinition action;
    action.uuid = Timer;
    action.name = i18n("Timer");
    action.icon = u"icon:tabler-hourglass"_s;
    action.tooltip = i18n("Counts down. Press to start or pause, hold to start over.");
    action.states = {StateDefinition{.image = action.icon}};
    action.actsOnPress = true;
    return {action};
}

QUrl TimerActions::settingsComponent(const QString &action) const
{
    Q_UNUSED(action)
    return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/TimerSettings.qml"_s);
}

QString TimerActions::format(qint64 milliseconds)
{
    const qint64 seconds = (milliseconds + 999) / 1000;
    const auto two = [](qint64 number) {
        return u"%1"_s.arg(number, 2, 10, '0'_L1);
    };
    return seconds < 3600 ? u"%1:%2"_s.arg(seconds / 60).arg(two(seconds % 60)) : u"%1:%2:%3"_s.arg(seconds / 3600).arg(two(seconds / 60 % 60), two(seconds % 60));
}

void TimerActions::show(const QString &context, Countdown &countdown)
{
    if (!countdown.visible) {
        return;
    }
    const qint64 left = countdown.remaining();
    const QString image = draw(format(left), double(left) / double(countdown.length), countdown.end != 0);
    if (image != countdown.image) {
        countdown.image = image;
        Q_EMIT imageRequested(context, image, -1);
    }
}

void TimerActions::appear(const ActionEvent &event)
{
    Countdown &countdown = m_countdowns[event.context];
    countdown.visible = true;
    countdown.name = event.title;
    countdown.device = event.device;
    countdown.image.clear();
    settingsEdited(event);
}

void TimerActions::settingsEdited(const ActionEvent &event)
{
    const auto countdown = m_countdowns.find(event.context);
    if (countdown == m_countdowns.end()) {
        return;
    }
    if (const qint64 length = lengthOf(event.settings); length != countdown->length) {
        countdown->length = length;
        countdown->left = length;
        countdown->end = 0;
    }
    show(event.context, *countdown);
}

void TimerActions::disappear(const ActionEvent &event)
{
    const auto countdown = m_countdowns.find(event.context);
    if (countdown == m_countdowns.end()) {
        return;
    }
    countdown->visible = false;
    if (countdown->isFresh()) {
        m_countdowns.erase(countdown);
    }
    if (m_held == event.context) {
        m_hold.stop();
    }
}

void TimerActions::keyDown(const ActionEvent &event)
{
    m_held = event.context;
    m_hold.start();
}

void TimerActions::keyUp(const ActionEvent &event)
{
    if (m_held != event.context || !m_hold.isActive()) {
        return; // it was held, and starts over
    }
    m_hold.stop();
    Countdown &countdown = m_countdowns[event.context];
    countdown.name = event.title;
    countdown.device = event.device;
    countdown.length = lengthOf(event.settings);
    const qint64 left = countdown.remaining();
    if (countdown.end != 0) {
        countdown.left = left;
        countdown.end = 0;
    } else if (left == 0) {
        countdown.left = countdown.length; // it was over
    } else {
        countdown.end = QDateTime::currentMSecsSinceEpoch() + left;
        m_tick.start();
    }
    show(event.context, countdown);
}

void TimerActions::update()
{
    bool running = false;
    QList<std::pair<QString, Countdown>> over;
    for (auto it = m_countdowns.begin(); it != m_countdowns.end(); ++it) {
        if (it->end == 0) {
            continue;
        }
        if (it->remaining() == 0) {
            it->end = 0;
            it->left = 0;
            over.append({it.key(), *it});
        } else {
            running = true;
        }
        show(it.key(), *it);
    }
    if (!running) {
        m_tick.stop();
    }
    for (const auto &[context, countdown] : std::as_const(over)) {
        Q_EMIT feedbackRequested(context, true);
        Q_EMIT finished(context, countdown.name, countdown.device);
    }
}
