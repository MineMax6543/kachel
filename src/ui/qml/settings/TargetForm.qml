// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Chooses between the next, the previous and a certain desktop or activity. */
SettingsForm {
    id: root

    required property string nextText
    required property string previousText
    required property var targets

    readonly property var choices: [
        {
            "name": nextText,
            "mode": "next"
        },
        {
            "name": previousText,
            "mode": "previous"
        },
        ...targets.map(target => ({
                    "name": target.name,
                    "mode": "goto",
                    "target": target.id
                }))
    ]

    QQC2.ComboBox {
        Kirigami.FormData.label: i18nc("@label:listbox", "Change to:")
        objectName: "targetBox"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        model: root.choices
        textRole: "name"
        currentIndex: root.choices.findIndex(choice => choice.mode === (root.settings.mode ?? "next") && choice.target === root.settings.target)
        // Still names a target that is gone.
        displayText: currentIndex < 0 ? root.settings.name ?? "" : currentText
        onActivated: index => root.edited(root.choices[index])
    }
}
