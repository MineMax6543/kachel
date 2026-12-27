// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    readonly property string target: settings.target ?? "output"
    readonly property string command: settings.command ?? "up"
    readonly property var targets: {
        const apps = [...Desktop.audioApps];
        // The chosen app stays in the list while it is silent.
        if (target !== "output" && target !== "input" && !apps.includes(target)) {
            apps.push(target);
        }
        return [
            {
                "value": "output",
                "text": i18n("Speakers")
            },
            {
                "value": "input",
                "text": i18n("Microphone")
            },
            ...apps.map(name => ({
                        "value": name,
                        "text": name
                    }))
        ];
    }

    ChoiceBox {
        Kirigami.FormData.label: i18nc("@label:listbox volume of", "Volume of:")
        objectName: "volumeTarget"
        model: root.targets
        value: root.target
        onChosen: value => root.set("target", value)
    }

    ChoiceBox {
        Kirigami.FormData.label: i18nc("@label:listbox", "When pressed:")
        objectName: "volumeCommand"
        visible: !root.onDial
        model: [
            {
                "value": "up",
                "text": i18n("Increase by")
            },
            {
                "value": "down",
                "text": i18n("Decrease by")
            },
            {
                "value": "set",
                "text": i18n("Set to")
            },
            {
                "value": "mute",
                "text": i18n("Mute or unmute")
            }
        ]
        value: root.command
        onChosen: value => root.edited({
            "target": root.target,
            "command": value
        })
    }

    QQC2.SpinBox {
        visible: root.command !== "mute" && !root.onDial
        from: root.command === "set" ? 0 : 1
        to: root.command === "set" ? 100 : 50
        stepSize: root.command === "set" ? 5 : 1
        value: root.settings.value ?? (root.command === "set" ? 50 : 5)
        textFromValue: value => i18nc("percentage", "%1%", value)
        valueFromText: text => parseInt(text)
        Accessible.name: i18n("Percent")
        onValueModified: root.set("value", value)
    }

    QQC2.SpinBox {
        objectName: "volumeStep"
        Kirigami.FormData.label: i18nc("@label:spinbox how much one notch of a dial changes", "Each notch:")
        visible: root.onDial
        from: 1
        to: 20
        value: root.settings.step ?? 2
        textFromValue: value => i18nc("percentage", "%1%", value)
        valueFromText: text => parseInt(text)
        onValueModified: root.set("step", value)
    }

    QQC2.Label {
        Layout.fillWidth: true
        visible: Qt.platform.os !== "osx" // which has no volume for single apps
        text: i18n("Apps are listed here while they play sound.")
        font: Kirigami.Theme.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
}
