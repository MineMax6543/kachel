// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    readonly property string mode: settings.mode ?? "set"

    QQC2.ComboBox {
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        Kirigami.FormData.label: i18nc("@label:listbox", "When pressed:")
        visible: !root.onDial
        textRole: "text"
        valueRole: "value"
        model: [
            {
                "text": i18n("Set brightness to"),
                "value": "set"
            },
            {
                "text": i18n("Increase by"),
                "value": "increase"
            },
            {
                "text": i18n("Decrease by"),
                "value": "decrease"
            }
        ]
        currentIndex: ["set", "increase", "decrease"].indexOf(root.mode)
        onActivated: root.edited({
            "mode": currentValue,
            "value": currentValue === "set" ? 100 : 10
        })
    }

    QQC2.SpinBox {
        visible: !root.onDial
        from: root.mode === "set" ? 0 : 1
        to: 100
        stepSize: 5
        value: root.settings.value ?? (root.mode === "set" ? 100 : 10)
        textFromValue: value => i18nc("percentage", "%1%", value)
        valueFromText: text => parseInt(text)
        Accessible.name: i18n("Percent")
        onValueModified: root.set("value", value)
    }
}
