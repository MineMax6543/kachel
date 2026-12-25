// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

PreferencePage {
    FormCard.FormHeader {
        title: i18nc("@title:group", "Startup")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            objectName: "autostartItem"
            text: i18nc("@option:check", "Start at login")
            description: i18n("Kachel starts in the system tray, without a window.")
            checked: App.autostart
            onToggled: App.autostart = checked
        }
    }
    FormCard.FormSectionText {
        text: i18n("Kachel has to run for the keys to work. Closing its window keeps it running in the system tray.")
    }
}
