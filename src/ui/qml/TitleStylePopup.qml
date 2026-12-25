// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls
import org.kachel.ui

/** How the title of the selected key looks. */
QQC2.Popup {
    id: root

    required property KeyEditor editor

    padding: Kirigami.Units.largeSpacing * 2
    margins: Kirigami.Units.smallSpacing

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.CheckBox {
            text: i18nc("@option:check", "Show title")
            checked: root.editor.titleVisible
            onToggled: root.editor.titleVisible = checked
        }

        RowLayout {
            spacing: Kirigami.Units.smallSpacing

            Repeater {
                model: [
                    {
                        "icon": "tabler-layout-align-top",
                        "name": i18nc("@action:button title position", "Top")
                    },
                    {
                        "icon": "tabler-layout-align-middle",
                        "name": i18nc("@action:button title position", "Middle")
                    },
                    {
                        "icon": "tabler-layout-align-bottom",
                        "name": i18nc("@action:button title position", "Bottom")
                    }
                ]

                IconButton {
                    required property int index
                    required property var modelData

                    objectName: "alignment" + index
                    icon.name: modelData.icon
                    text: modelData.name
                    toggle: true
                    active: root.editor.titleAlignment === index
                    onClicked: root.editor.titleAlignment = index
                }
            }

            Kirigami.Separator {
                Layout.fillHeight: true
            }

            IconButton {
                icon.name: "tabler-bold"
                text: i18nc("@action:button", "Bold")
                toggle: true
                active: root.editor.titleBold
                onClicked: root.editor.titleBold = !root.editor.titleBold
            }
            IconButton {
                icon.name: "tabler-italic"
                text: i18nc("@action:button", "Italic")
                toggle: true
                active: root.editor.titleItalic
                onClicked: root.editor.titleItalic = !root.editor.titleItalic
            }
            IconButton {
                icon.name: "tabler-underline"
                text: i18nc("@action:button", "Underline")
                toggle: true
                active: root.editor.titleUnderline
                onClicked: root.editor.titleUnderline = !root.editor.titleUnderline
            }
        }

        RowLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.SpinBox {
                from: 6
                to: 36
                value: root.editor.titleSize
                Accessible.name: i18n("Title size")
                onValueModified: root.editor.titleSize = value
            }
            KQuickControls.ColorButton {
                color: root.editor.titleColor
                dialogTitle: i18nc("@title:window", "Title Color")
                onAccepted: color => root.editor.titleColor = color
            }
        }
    }
}
