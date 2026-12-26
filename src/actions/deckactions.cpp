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
    ActionDefinition light = define(Brightness, i18n("Brightness"), u"icon:tabler-sun"_s, i18n("Changes the brightness of the deck"));
    light.supportsDials = true;
    light.dialLayout = u"$B1"_s;
    light.dialHints = {i18nc("what turning a dial does", "Change the brightness"), i18nc("what pressing a dial does", "Full brightness")};
    return {
        define(CoreActions::Folder, i18n("Folder"), u"icon:tabler-folder"_s, i18n("Opens a page with more keys")),
        back,
        define(PreviousPage, i18n("Previous Page"), u"icon:tabler-chevron-left"_s, i18n("Goes to the previous page")),
        define(NextPage, i18n("Next Page"), u"icon:tabler-chevron-right"_s, i18n("Goes to the next page")),
        define(GoToPage, i18n("Go to Page"), u"icon:tabler-file-symlink"_s, i18n("Goes to a certain page")),
        define(SwitchProfile, i18n("Switch Profile"), u"icon:tabler-switch-horizontal"_s, i18n("Changes to another profile")),
        light,
        define(Sleep, i18n("Sleep"), u"icon:tabler-moon"_s, i18n("Starts the screensaver, or turns the deck dark. The next key press wakes it.")),
    };
}

QUrl DeckActions::settingsComponent(const QString &action) const
{
    if (action == SwitchProfile) {
        return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/SwitchProfileSettings.qml"_s);
    }
    if (action == GoToPage) {
        return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/GoToPageSettings.qml"_s);
    }
    if (action == Brightness) {
        return QUrl(u"qrc:/qt/qml/org/kachel/ui/settings/BrightnessSettings.qml"_s);
    }
    return {};
}

void DeckActions::appear(const ActionEvent &event)
{
    if (event.isDial && event.action == Brightness) {
        m_dials.insert(event.context, event.device);
        show(event.context, event.deck->brightness());
    }
}

void DeckActions::disappear(const ActionEvent &event)
{
    m_dials.remove(event.context);
}

void DeckActions::brightnessChanged(const QString &device, int percent)
{
    for (auto dial = m_dials.cbegin(); dial != m_dials.cend(); ++dial) {
        if (*dial == device) {
            show(dial.key(), percent);
        }
    }
}

void DeckActions::show(const QString &context, int percent)
{
    Q_EMIT stripRequested(context, {{u"title"_s, i18n("Brightness")}, {u"value"_s, i18nc("percentage", "%1%", percent)}, {u"indicator"_s, percent}});
}

void DeckActions::dialTurned(const ActionEvent &event, int ticks, bool pressed)
{
    Q_UNUSED(pressed)
    if (event.action == Brightness) {
        event.deck->setBrightness(std::clamp(event.deck->brightness() + 2 * ticks, 5, 100));
    }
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
        } else if (const int page = event.settings["page"_L1].toInt(); page > 0) {
            event.deck->showPage(page);
        }
    } else if (event.action == GoToPage) {
        if (!event.deck->showPage(event.settings["page"_L1].toInt(1))) {
            Q_EMIT feedbackRequested(event.context, false);
        }
    } else if (event.action == Sleep) {
        event.deck->sleep();
    } else if (event.action == Brightness && event.isDial) {
        event.deck->setBrightness(100);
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
