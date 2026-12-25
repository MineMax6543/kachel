// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.iconthemes as KIconThemes
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls
import org.kachel.ui

/** Look and settings of the selected key. */
Item {
    id: root

    readonly property KeyEditor editor: App.editor

    signal removeRequested

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !root.editor.occupied
        text: root.editor.key < 0 ? i18n("Select a key") : i18n("This key is empty")
        explanation: i18n("Drag an action from the list onto a key.")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        visible: root.editor.occupied
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true

            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                elide: Text.ElideRight
                text: root.editor.category.length > 0 ? i18nc("@title category, action", "%1: %2", root.editor.category, root.editor.actionName) : root.editor.actionName
            }

            IconButton {
                icon.name: "edit-delete"
                text: i18nc("@action:button", "Remove from Key")
                onClicked: root.removeRequested()
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: root.editor.missing
            type: Kirigami.MessageType.Warning
            text: i18n("The plugin for this key is not installed. The key keeps its settings and works again once the plugin is back.")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Kirigami.Units.gridUnit

            Kirigami.FormLayout {
                Layout.alignment: Qt.AlignTop
                Layout.fillWidth: false
                Layout.preferredWidth: Math.min(root.width * 0.46, Kirigami.Units.gridUnit * 24)
                wideMode: true

                QQC2.ComboBox {
                    Kirigami.FormData.label: i18nc("@label:listbox state of the key", "State:")
                    visible: root.editor.stateNames.length > 1
                    model: root.editor.stateNames
                    currentIndex: root.editor.stateIndex
                    onActivated: index => root.editor.stateIndex = index
                }

                QQC2.TextArea {
                    id: titleField

                    Kirigami.FormData.label: i18nc("@label:textbox", "Title:")
                    objectName: "titleField"
                    Layout.fillWidth: true
                    enabled: root.editor.titleEditable
                    wrapMode: TextEdit.NoWrap
                    placeholderText: root.editor.titleEditable ? i18nc("@info:placeholder", "Set by the action") : i18nc("@info:placeholder", "This action sets its own title")
                    KeyNavigation.priority: KeyNavigation.BeforeItem
                    KeyNavigation.tab: showTitle
                    onTextChanged: {
                        if (activeFocus && text !== root.editor.title) {
                            root.editor.title = text;
                        }
                    }

                    Connections {
                        target: root.editor

                        function onChanged(): void {
                            // Only write real changes, or the cursor would jump while typing.
                            if (titleField.text !== root.editor.title) {
                                titleField.text = root.editor.title;
                            }
                        }
                    }
                }

                RowLayout {
                    enabled: root.editor.titleEditable
                    spacing: Kirigami.Units.smallSpacing

                    IconButton {
                        id: showTitle

                        icon.name: root.editor.titleVisible ? "view-visible" : "view-hidden"
                        text: i18nc("@action:button", "Show Title")
                        toggle: true
                        active: root.editor.titleVisible
                        onClicked: root.editor.titleVisible = !root.editor.titleVisible
                    }

                    Repeater {
                        model: [
                            {
                                "icon": "align-vertical-top",
                                "name": i18nc("@action:button title position", "Top")
                            },
                            {
                                "icon": "align-vertical-center",
                                "name": i18nc("@action:button title position", "Middle")
                            },
                            {
                                "icon": "align-vertical-bottom",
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

                    IconButton {
                        icon.name: "format-text-bold"
                        text: i18nc("@action:button", "Bold")
                        toggle: true
                        active: root.editor.titleBold
                        onClicked: root.editor.titleBold = !root.editor.titleBold
                    }
                    IconButton {
                        icon.name: "format-text-italic"
                        text: i18nc("@action:button", "Italic")
                        toggle: true
                        active: root.editor.titleItalic
                        onClicked: root.editor.titleItalic = !root.editor.titleItalic
                    }
                    IconButton {
                        icon.name: "format-text-underline"
                        text: i18nc("@action:button", "Underline")
                        toggle: true
                        active: root.editor.titleUnderline
                        onClicked: root.editor.titleUnderline = !root.editor.titleUnderline
                    }
                }

                RowLayout {
                    enabled: root.editor.titleEditable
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

                RowLayout {
                    Kirigami.FormData.label: i18nc("@label picture on the key", "Picture:")
                    spacing: Kirigami.Units.smallSpacing

                    QQC2.Button {
                        text: i18nc("@action:button", "Icon…")
                        icon.name: "preferences-desktop-icons"
                        onClicked: iconDialog.open()
                    }
                    QQC2.Button {
                        text: i18nc("@action:button", "File…")
                        icon.name: "document-open"
                        onClicked: fileDialog.open()
                    }
                    IconButton {
                        visible: root.editor.hasOwnImage
                        icon.name: "edit-undo"
                        text: i18nc("@action:button", "Use Original Picture")
                        onClicked: root.editor.resetImage()
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillHeight: true
            }

            Loader {
                id: pageLoader

                // Stays loaded once used, so that the next page appears faster.
                property bool used: false

                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.editor.settingsPage.length > 0
                active: used
                source: "PluginPages.qml"
                onVisibleChanged: used = used || visible
                Component.onCompleted: used = visible
                onLoaded: item.context = Qt.binding(() => root.editor.settingsPage)
            }

            QQC2.ScrollView {
                visible: !pageLoader.visible
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth

                Loader {
                    id: settingsLoader

                    objectName: "settingsLoader"
                    width: parent.width
                    source: root.editor.settingsComponent
                    onLoaded: item.settings = Qt.binding(() => root.editor.settings)

                    Connections {
                        target: settingsLoader.item
                        ignoreUnknownSignals: true

                        function onEdited(settings: var): void {
                            root.editor.settings = settings;
                        }
                    }
                }
            }
        }
    }

    KIconThemes.IconDialog {
        id: iconDialog

        onAccepted: root.editor.setImageIcon(iconName)
    }

    Dialogs.FileDialog {
        id: fileDialog

        title: i18nc("@title:window", "Choose Picture")
        nameFilters: [i18n("Pictures (%1)", "*.png *.jpg *.jpeg *.svg *.webp *.gif")]
        onAccepted: {
            if (!root.editor.setImageFile(selectedFile)) {
                applicationWindow().showPassiveNotification(i18n("This file is not a picture that can be used."));
            }
        }
    }
}
