// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"
#include "core/actionbackend.h"

class ActionRegistry;

/** Turns actions and profiles into what the core understands, and back. */
namespace Convert
{
/** @p backend is the ID of the one who provides the action. */
core::Action action(const ActionDefinition &action, const QString &backend = {});
ActionDefinition action(const core::Action &action);
rust::Vec<core::Action> actions(const ActionRegistry &registry);

core::Style style(const TitleStyle &style);
TitleStyle style(const core::Style &style);
core::Appearance appearance(const KeyAppearance &appearance);
core::KeyData key(int key, const ActionInstance &instance);
ActionInstance key(const core::KeyData &key);
Page page(const core::PageData &page);
core::ProfileOptions options(const ProfileOptions &options);
core::ProfileData profile(const Profile &profile);
Profile profile(const core::ProfileData &profile);
QList<Profile> profiles(const rust::Vec<core::ProfileData> &profiles);

core::Event event(const ActionEvent &event);
ActionEvent event(const core::Event &event, DeckNavigator *deck);
}
