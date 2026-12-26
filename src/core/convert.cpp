// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/convert.h"

#include "core/actionregistry.h"

using Bridge::json;
using Bridge::list;
using Bridge::text;

static core::State convert(const StateDefinition &state)
{
    return {
        .image = text(state.image),
        .name = text(state.name),
        .title = text(state.title),
        .show_title = state.showTitle,
        .title_alignment = text(state.titleAlignment),
        .title_color = text(state.titleColor),
        .font_family = text(state.fontFamily),
        .font_size = state.fontSize,
        .font_style = text(state.fontStyle),
        .font_underline = state.fontUnderline,
    };
}

core::Action Convert::action(const ActionDefinition &action, const QString &backend)
{
    core::Action converted{
        .backend = text(backend),
        .uuid = text(action.uuid),
        .name = text(action.name),
        .icon = text(action.icon),
        .tooltip = text(action.tooltip),
        .property_inspector = text(action.propertyInspector),
        .states = {},
        .supports_keys = action.supportsKeys,
        .supports_dials = action.supportsDials,
        .dial_layout = text(action.dialLayout),
        .dial_icon = text(action.dialIcon),
        .dial_background = text(action.dialBackground),
        .dial_hints = list(action.dialHints),
        .user_title_enabled = action.userTitleEnabled,
        .automatic_states = action.automaticStates,
        .visible = action.visible,
        .in_multi_actions = action.inMultiActions,
        .in_key_logic = action.inKeyLogic,
        .opens_view = action.opensView,
        .acts_on_press = action.actsOnPress,
    };
    for (const StateDefinition &each : action.states) {
        converted.states.push_back(convert(each));
    }
    return converted;
}

ActionDefinition Convert::action(const core::Action &action)
{
    ActionDefinition converted{
        .uuid = text(action.uuid),
        .name = text(action.name),
        .icon = text(action.icon),
        .tooltip = text(action.tooltip),
        .propertyInspector = text(action.property_inspector),
        .supportsKeys = action.supports_keys,
        .supportsDials = action.supports_dials,
        .dialLayout = text(action.dial_layout),
        .dialIcon = text(action.dial_icon),
        .dialBackground = text(action.dial_background),
        .dialHints = list(action.dial_hints),
        .userTitleEnabled = action.user_title_enabled,
        .automaticStates = action.automatic_states,
        .visible = action.visible,
        .inMultiActions = action.in_multi_actions,
        .inKeyLogic = action.in_key_logic,
        .opensView = action.opens_view,
        .actsOnPress = action.acts_on_press,
    };
    for (const core::State &state : action.states) {
        converted.states.append({
            .image = text(state.image),
            .name = text(state.name),
            .title = text(state.title),
            .showTitle = state.show_title,
            .titleAlignment = text(state.title_alignment),
            .titleColor = text(state.title_color),
            .fontFamily = text(state.font_family),
            .fontSize = state.font_size,
            .fontStyle = text(state.font_style),
            .fontUnderline = state.font_underline,
        });
    }
    return converted;
}

rust::Vec<core::Action> Convert::actions(const ActionRegistry &registry)
{
    rust::Vec<core::Action> actions;
    for (const ActionRegistry::Entry &entry : registry.entries()) {
        actions.push_back(action(entry.definition, entry.backend->id()));
    }
    return actions;
}

core::Style Convert::style(const TitleStyle &style)
{
    return {
        .visible = style.visible,
        .alignment = core::Alignment(style.alignment),
        .color = style.color.rgba(),
        .family = text(style.family),
        .size = style.size,
        .bold = style.bold,
        .italic = style.italic,
        .underline = style.underline,
    };
}

TitleStyle Convert::style(const core::Style &style)
{
    return {
        .visible = style.visible,
        .alignment = TitleStyle::Alignment(style.alignment),
        .color = QColor::fromRgba(style.color),
        .family = text(style.family),
        .size = style.size,
        .bold = style.bold,
        .italic = style.italic,
        .underline = style.underline,
    };
}

core::Appearance Convert::appearance(const KeyAppearance &appearance)
{
    return {.title = text(appearance.title), .image = text(appearance.image), .style = style(appearance.style)};
}

static rust::Vec<core::Appearance> looks(const ActionInstance &instance)
{
    rust::Vec<core::Appearance> looks;
    for (const KeyAppearance &each : instance.appearance) {
        looks.push_back(Convert::appearance(each));
    }
    return looks;
}

core::KeyData Convert::key(int key, const ActionInstance &instance)
{
    core::KeyData converted{
        .key = key,
        .context = text(instance.context),
        .action = text(instance.action),
        .settings = json(instance.settings),
        .resources = json(instance.resources),
        .state = instance.state,
        .appearance = looks(instance),
        .steps = {},
    };
    for (const ActionInstance &step : instance.steps) {
        converted.steps.push_back({
            .lane = step.lane,
            .context = text(step.context),
            .action = text(step.action),
            .settings = json(step.settings),
            .resources = json(step.resources),
            .state = step.state,
            .appearance = looks(step),
        });
    }
    return converted;
}

/** What keys and steps have in common. */
static ActionInstance common(const auto &data)
{
    ActionInstance instance{
        .context = text(data.context),
        .action = text(data.action),
        .settings = json(data.settings),
        .resources = json(data.resources),
        .state = data.state,
        .appearance = {},
        .steps = {},
    };
    for (const core::Appearance &each : data.appearance) {
        instance.appearance.append({.title = text(each.title), .image = text(each.image), .style = Convert::style(each.style)});
    }
    return instance;
}

ActionInstance Convert::key(const core::KeyData &key)
{
    ActionInstance instance = common(key);
    for (const core::StepData &step : key.steps) {
        instance.steps.append(common(step));
        instance.steps.last().lane = step.lane;
    }
    return instance;
}

Page Convert::page(const core::PageData &page)
{
    Page converted{.id = text(page.id), .parent = text(page.parent)};
    for (const core::KeyData &each : page.keys) {
        converted.keys.insert(each.key, key(each));
    }
    return converted;
}

core::ProfileOptions Convert::options(const ProfileOptions &options)
{
    return {.carousel = options.carousel, .resume = options.resume, .page_keys = options.pageKeys, .last_page_key = options.lastPageKey, .brightness = options.brightness};
}

core::ProfileData Convert::profile(const Profile &profile)
{
    core::ProfileData converted{.id = text(profile.id), .name = text(profile.name), .pages = {}, .apps = list(profile.apps), .options = options(profile.options), .background = text(profile.background)};
    for (const Page &page : profile.pages) {
        core::PageData data{.id = text(page.id), .parent = text(page.parent), .keys = {}};
        for (auto it = page.keys.begin(); it != page.keys.end(); ++it) {
            data.keys.push_back(key(it.key(), *it));
        }
        converted.pages.push_back(std::move(data));
    }
    return converted;
}

Profile Convert::profile(const core::ProfileData &profile)
{
    const core::ProfileOptions &options = profile.options;
    Profile converted{.id = text(profile.id),
                      .name = text(profile.name),
                      .apps = list(profile.apps),
                      .options = {.carousel = options.carousel, .resume = options.resume, .pageKeys = options.page_keys, .lastPageKey = options.last_page_key, .brightness = options.brightness},
                      .background = text(profile.background)};
    for (const core::PageData &each : profile.pages) {
        converted.pages.append(page(each));
    }
    return converted;
}

QList<Profile> Convert::profiles(const rust::Vec<core::ProfileData> &profiles)
{
    QList<Profile> converted;
    for (const core::ProfileData &each : profiles) {
        converted.append(profile(each));
    }
    return converted;
}

core::Event Convert::event(const ActionEvent &event)
{
    return {
        .valid = true,
        .context = text(event.context),
        .action = text(event.action),
        .device = text(event.device),
        .is_dial = event.isDial,
        .column = event.column,
        .row = event.row,
        .state = event.state,
        .settings = json(event.settings),
        .resources = json(event.resources),
        .title = text(event.title),
        .style = style(event.style),
        .in_multi = event.inMulti,
    };
}

ActionEvent Convert::event(const core::Event &event, DeckNavigator *deck)
{
    return {
        .context = text(event.context),
        .action = text(event.action),
        .device = text(event.device),
        .isDial = event.is_dial,
        .column = event.column,
        .row = event.row,
        .state = event.state,
        .settings = json(event.settings),
        .resources = json(event.resources),
        .title = text(event.title),
        .style = style(event.style),
        .inMulti = event.in_multi,
        .deck = deck,
    };
}
