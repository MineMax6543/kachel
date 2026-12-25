// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.Button {
        Kirigami.FormData.label: i18nc("@label:chooser", "Shows:")
        objectName: "sensorButton"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        text: root.settings.name ?? i18n("CPU usage")
        icon.name: "utilities-system-monitor"
        onClicked: {
            picker.active = true;
            picker.item.open();
        }
    }

    QQC2.TextField {
        Kirigami.FormData.label: i18nc("@label:textbox text on the key", "Label:")
        objectName: "sensorLabel"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        placeholderText: i18nc("@info:placeholder", "Automatic")
        text: root.settings.label ?? ""
        onTextEdited: root.set("label", text)
    }

    RowLayout {
        Kirigami.FormData.label: i18nc("@label", "Graph:")
        spacing: Kirigami.Units.smallSpacing

        QQC2.CheckBox {
            objectName: "sensorGraph"
            text: i18nc("@option:check", "Show the last minute")
            checked: root.settings.graph ?? true
            onToggled: root.set("graph", checked)
        }
        KQuickControls.ColorButton {
            visible: root.settings.graph ?? true
            color: root.settings.color ?? "#3daee9"
            dialogTitle: i18nc("@title:window", "Graph Color")
            onAccepted: color => root.set("color", color.toString())
        }
    }

    // The list is long, so it is made only when needed.
    Loader {
        id: picker

        active: false
        visible: false
        sourceComponent: PickerDialog {
            id: dialog

            title: i18nc("@title:window", "Choose What to Show")
            kind: "sensor"
            grouped: true
            emptyText: i18n("Nothing found")
            parent: root.QQC2.Overlay.overlay
            model: SensorModel {
                filterText: dialog.searchText
            }
            onPicked: (itemId, name) => root.edited(Object.assign({}, root.settings, {
                "sensor": itemId,
                "name": name
            }))
        }
    }
}
