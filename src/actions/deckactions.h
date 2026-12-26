// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "core/coreactions.h"

#include <QHash>

/** Built-in actions that control the deck itself: folders, pages, profiles, brightness. */
class DeckActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView NextPage = CoreActions::NextPage;
    static constexpr QLatin1StringView PreviousPage = CoreActions::PreviousPage;
    static constexpr QLatin1StringView SwitchProfile{"kachel.profile.switch"};
    static constexpr QLatin1StringView Brightness{"kachel.brightness"};
    static constexpr QLatin1StringView GoToPage{"kachel.page.goto"};
    static constexpr QLatin1StringView Sleep{"kachel.sleep"};

    using ActionBackend::ActionBackend;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void appear(const ActionEvent &event) override;
    void disappear(const ActionEvent &event) override;
    void keyDown(const ActionEvent &event) override;
    void dialTurned(const ActionEvent &event, int ticks, bool pressed) override;
    void brightnessChanged(const QString &device, int percent) override;

private:
    /** Writes the brightness of the deck above its dial. */
    void show(const QString &context, int percent);

    QHash<QString, QString> m_dials; ///< that show the brightness: context to device
};
