// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"
#include "core/coreactions.h"

/** Built-in actions that control the deck itself: folders, pages, profiles, brightness. */
class DeckActions : public ActionBackend
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView NextPage = CoreActions::NextPage;
    static constexpr QLatin1StringView PreviousPage = CoreActions::PreviousPage;
    static constexpr QLatin1StringView SwitchProfile{"kachel.profile.switch"};
    static constexpr QLatin1StringView Brightness{"kachel.brightness"};

    using ActionBackend::ActionBackend;

    QString id() const override;
    QString category() const override;
    QString categoryIcon() const override;
    QList<ActionDefinition> actions() const override;
    QUrl settingsComponent(const QString &action) const override;
    void keyDown(const ActionEvent &event) override;
};
