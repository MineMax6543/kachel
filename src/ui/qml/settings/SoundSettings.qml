// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    RowLayout {
        Kirigami.FormData.label: i18nc("@label:textbox", "Sound file:")
        Layout.fillWidth: true

        QQC2.TextField {
            objectName: "soundField"
            Layout.fillWidth: true
            placeholderText: "~/Music/applause.ogg"
            text: root.settings.path ?? ""
            onTextEdited: root.set("path", text)
        }
        IconButton {
            icon.name: "tabler-file"
            text: i18nc("@action:button", "Choose File…")
            onClicked: fileDialog.open()
        }
    }

    QQC2.SpinBox {
        Kirigami.FormData.label: i18nc("@label:spinbox", "Volume:")
        from: 0
        to: 100
        stepSize: 5
        value: root.settings.volume ?? 100
        textFromValue: value => i18nc("percentage", "%1%", value)
        valueFromText: text => parseInt(text)
        onValueModified: root.set("volume", value)
    }

    ChoiceBox {
        Kirigami.FormData.label: i18nc("@label:listbox what pressing the key does while the sound plays", "Pressed again:")
        model: [
            {
                "value": "restart",
                "text": i18n("Starts over")
            },
            {
                "value": "stop",
                "text": i18n("Stops the sound")
            },
            {
                "value": "overlap",
                "text": i18n("Plays it once more on top")
            }
        ]
        value: root.settings.again ?? "restart"
        onChosen: value => root.set("again", value)
    }

    QQC2.CheckBox {
        text: i18nc("@option:check", "Repeat until stopped")
        checked: root.settings.repeat ?? false
        onToggled: root.set("repeat", checked)
    }

    Dialogs.FileDialog {
        id: fileDialog

        nameFilters: [i18n("Sounds (%1)", "*.mp3 *.ogg *.oga *.opus *.wav *.flac *.m4a *.aac"), i18n("All files (%1)", "*")]
        onAccepted: root.set("path", decodeURIComponent(selectedFile.toString().replace(/^file:\/\//, "")))
    }
}
