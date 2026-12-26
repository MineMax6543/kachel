// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Leads from a key to the actions it is made of. */
SettingsForm {
    QQC2.Button {
        Kirigami.FormData.label: i18nc("@label", "Actions:")
        objectName: "editSteps"
        icon.name: "tabler-list-check"
        text: App.editor.stepsOpen ? i18nc("@action:button", "Back to the Deck") : i18nc("@action:button", "Edit Actions")
        onClicked: App.editor.stepsOpen = !App.editor.stepsOpen
    }
}
