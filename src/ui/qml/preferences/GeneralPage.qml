// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

PreferencePage {
    id: root

    readonly property string extension: App.shellExtension

    FormCard.FormHeader {
        title: i18nc("@title:group", "Startup")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            objectName: "autostartItem"
            text: i18nc("@option:check", "Start at login")
            description: i18n("Kachel starts without a window.")
            checked: App.autostart
            onToggled: App.autostart = checked
        }
    }
    FormCard.FormSectionText {
        text: i18n("Kachel has to run for the keys to work. Closing its window keeps it running. To see it again, use the system tray or start Kachel once more.")
    }
    FormCard.FormCard {
        FormCard.FormButtonDelegate {
            objectName: "quitItem"
            text: i18nc("@action:button", "Quit Kachel")
            icon.name: "tabler-logout"
            onClicked: App.quit()
        }
    }

    FormCard.FormHeader {
        visible: root.extension.length > 0
        title: i18nc("@title:group", "GNOME")
    }
    FormCard.FormCard {
        visible: root.extension.length > 0

        FormCard.FormButtonDelegate {
            objectName: "shellExtensionItem"
            enabled: root.extension === "off"
            text: root.extension === "on" ? i18n("The GNOME extension is on") : i18nc("@action:button", "Turn On the GNOME Extension")
            description: root.extension === "missing" ? i18n("GNOME does not know it yet. Log out and in again after installing Kachel.") : ""
            icon.name: root.extension === "on" ? "tabler-check" : "tabler-puzzle"
            onClicked: App.enableShellExtension()
        }
    }
    FormCard.FormSectionText {
        visible: root.extension.length > 0
        text: i18n("GNOME needs it for profiles that follow the active app, and for the actions Windows and Virtual Desktop.")
    }
}
