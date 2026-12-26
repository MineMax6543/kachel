// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <QTimer>

#include <map>
#include <memory>

namespace KSysGuard
{
class Sensor;
}
class TaskManager;

/** Shows values that Plasma measures, such as load and temperatures, and what runs. */
class SystemActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Monitor{"kachel.sensor"};
    static constexpr QLatin1StringView Tasks{"kachel.taskmanager"};
    static constexpr QLatin1StringView DefaultSensor{"cpu/all/usage"};

    explicit SystemActions(QObject *parent = nullptr);
    ~SystemActions() override;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void settingsEdited(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void viewKeyDown(const QString &context, const QString &key) override;
    bool viewBack(const QString &context) override;
    void viewClosed(const QString &context) override;

    struct Graph {
        QString label;
        QString value;
        QList<double> history; ///< from 0 to 1, the newest last
        QString color;
        QString note = {}; ///< a small line below the value
    };
    /** Draws a key as SVG. */
    static QString draw(const Graph &graph);

private:
    struct Source {
        Source();
        ~Source();
        std::unique_ptr<KSysGuard::Sensor> sensor;
        QList<double> history; ///< one value per second, the newest last
    };
    struct Key {
        QJsonObject settings;
        QString image; ///< as sent last
    };

    void measure();
    void refresh(const QString &context, Key &key);
    void removeUnused();

    std::map<QString, Source> m_sources; ///< by sensor ID
    QHash<QString, TaskManager *> m_views; ///< the open ones, by context
    QHash<QString, Key> m_keys; ///< the visible ones, by context
    QTimer m_clock;
    QTimer m_tidy;
};
