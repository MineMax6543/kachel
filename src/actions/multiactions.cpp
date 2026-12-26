// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions/multiactions.h"

#include "core/coreactions.h"

#include <KLocalizedString>

using namespace Qt::StringLiterals;

static ActionDefinition define(QLatin1StringView uuid, const QString &name, const QString &icon, const QString &tooltip)
{
    ActionDefinition action;
    action.uuid = uuid;
    action.name = name;
    action.icon = icon;
    action.tooltip = tooltip;
    action.states = {StateDefinition{.image = icon}};
    return action;
}

QString MultiActions::id() const
{
    return u"kachel.multi"_s;
}

QString MultiActions::category() const
{
    return i18nc("category of actions that are made of several others", "Multi-Actions");
}

QString MultiActions::categoryIcon() const
{
    return u"icon:tabler-list-check"_s;
}

QList<ActionDefinition> MultiActions::actions() const
{
    ActionDefinition alternate = define(CoreActions::MultiSwitch, i18n("Multi-Action Switch"), u"icon:tabler-toggle-left"_s, i18n("Has two lists of actions and changes between them with every press"));
    alternate.states = {
        StateDefinition{.image = u"icon:tabler-toggle-left"_s, .name = i18nc("state of a key", "First list is next")},
        StateDefinition{.image = u"icon:tabler-toggle-right"_s, .name = i18nc("state of a key", "Second list is next")},
    };
    alternate.automaticStates = false; // the core knows when it is time
    ActionDefinition delay = define(CoreActions::Delay, i18n("Delay"), u"icon:tabler-clock-pause"_s, i18n("Waits before the next action"));
    delay.visible = false; // makes no sense on a key
    ActionDefinition dial = define(CoreActions::Dial, i18n("Dial Actions"), u"icon:tabler-adjustments"_s, i18n("Does different things when you turn the dial left or right, press it, or touch the strip above it"));
    dial.supportsKeys = false;
    dial.supportsDials = true;
    return {
        dial,
        define(CoreActions::Multi, i18n("Multi-Action"), u"icon:tabler-list-check"_s, i18n("Does several actions one after the other")),
        alternate,
        define(CoreActions::Random, i18n("Random Action"), u"icon:tabler-arrows-shuffle"_s, i18n("Does one of several actions")),
        define(CoreActions::KeyLogic, i18n("Key Logic"), u"icon:tabler-hand-click"_s, i18n("Does different things when you press the key, press it twice, or hold it")),
        delay,
    };
}

QUrl MultiActions::settingsComponent(const QString &action) const
{
    return QUrl(action == CoreActions::Delay ? u"qrc:/qt/qml/org/kachel/ui/settings/DelaySettings.qml"_s : u"qrc:/qt/qml/org/kachel/ui/settings/StepsSettings.qml"_s);
}
