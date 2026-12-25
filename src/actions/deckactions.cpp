// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions/deckactions.h"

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

QString DeckActions::id() const
{
    return u"kachel.deck"_s;
}

QString DeckActions::category() const
{
    return i18nc("category of actions", "Deck");
}

QString DeckActions::categoryIcon() const
{
    return u"icon:tabler-layout-grid"_s;
}

QList<ActionDefinition> DeckActions::actions() const
{
    ActionDefinition back = define(CoreActions::Back, i18n("Back"), u"icon:tabler-corner-left-up"_s, i18n("Leaves the folder"));
    back.visible = false; // placed automatically in every folder
    return {
        define(CoreActions::Folder, i18n("Folder"), u"icon:tabler-folder"_s, i18n("Opens a page with more keys")),
        back,
        define(PreviousPage, i18n("Previous Page"), u"icon:tabler-chevron-left"_s, i18n("Goes to the previous page")),
        define(NextPage, i18n("Next Page"), u"icon:tabler-chevron-right"_s, i18n("Goes to the next page")),
        define(SwitchProfile, i18n("Switch Profile"), u"icon:tabler-switch-horizontal"_s, i18n("Changes to another profile")),
        define(Brightness, i18n("Brightness"), u"icon:tabler-sun"_s, i18n("Changes the brightness of the deck")),
    };
}

QUrl DeckActions::settingsComponent(const QString &action) const
{
    if (action == SwitchProfile) {
        return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/SwitchProfileSettings.qml"_s);
    }
    if (action == Brightness) {
        return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/BrightnessSettings.qml"_s);
    }
    return {};
}

void DeckActions::keyDown(const ActionEvent &event)
{
    if (event.action == CoreActions::Folder) {
        event.deck->openFolder(event.settings[CoreActions::FolderPage].toString());
    } else if (event.action == CoreActions::Back) {
        event.deck->leaveFolder();
    } else if (event.action == PreviousPage) {
        event.deck->turnPage(-1);
    } else if (event.action == NextPage) {
        event.deck->turnPage(1);
    } else if (event.action == SwitchProfile) {
        if (!event.deck->switchProfile(event.settings["profile"_L1].toString())) {
            Q_EMIT feedbackRequested(event.context, false);
        }
    } else if (event.action == Brightness) {
        const QString mode = event.settings["mode"_L1].toString(u"set"_s);
        const int value = event.settings["value"_L1].toInt(mode == "set"_L1 ? 100 : 10);
        if (mode == "increase"_L1) {
            event.deck->setBrightness(event.deck->brightness() + value);
        } else if (mode == "decrease"_L1) {
            // Stops above zero, or the deck would go dark and look broken.
            event.deck->setBrightness(std::max(event.deck->brightness() - value, 5));
        } else {
            event.deck->setBrightness(value);
        }
    }
}
