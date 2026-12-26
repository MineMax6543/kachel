// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.iconthemes as KIconThemes
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Look and settings of the selected key. */
Item {
    id: root

    readonly property KeyEditor editor: App.editor
    /** The settings are those of a step, which has no look of its own. */
    readonly property bool isStep: editor.step.length > 0

    signal removeRequested

    function useImageFile(file: url): void {
        if (!editor.setImageFile(file)) {
            applicationWindow().showPassiveNotification(i18n("This file is not a picture that can be used."));
        }
    }

    QQC2.Label {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !root.editor.occupied
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        font.bold: true
        opacity: 0.7
        text: root.editor.key < 0 ? i18n("Select a key to set it up.") : i18n("Drag an action from the list onto this key.")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.gridUnit
        anchors.topMargin: Kirigami.Units.largeSpacing
        visible: root.editor.occupied
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                visible: root.editor.category.length > 0
                text: i18nc("@title category of the action, followed by its name", "%1:", root.editor.category)
                font.bold: true
            }
            QQC2.Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: root.editor.actionName
            }
            IconButton {
                icon.name: "tabler-trash"
                text: root.isStep ? i18nc("@action:button", "Remove This Action") : i18nc("@action:button", "Remove from Key")
                onClicked: root.removeRequested()
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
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
            Layout.topMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.gridUnit * 2

            QQC2.AbstractButton {
                id: preview

                objectName: "keyPicture"
                Layout.alignment: Qt.AlignTop
                implicitWidth: Kirigami.Units.gridUnit * 5
                implicitHeight: implicitWidth
                Accessible.name: i18nc("@action:button", "Change Picture")
                Accessible.role: Accessible.ButtonMenu
                enabled: !root.isStep
                onClicked: pictureMenu.popup(preview, 0, height)

                QQC2.ToolTip.text: Accessible.name
                QQC2.ToolTip.visible: hovered && !pictureMenu.visible
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                background: Rectangle {
                    radius: width * 0.18
                    color: "black"
                    border.width: 3
                    border.color: pictureDrop.containsDrag ? Kirigami.Theme.positiveTextColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, preview.hovered || preview.visualFocus ? 0.45 : 0.25)
                }

                contentItem: Item {
                    KeyImage {
                        anchors.fill: parent
                        anchors.margins: 3
                        roundness: 0.155
                        image: root.editor.image
                    }
                    Rectangle {
                        visible: !root.isStep
                        anchors {
                            top: parent.top
                            right: parent.right
                            margins: Kirigami.Units.smallSpacing + 2
                        }
                        width: Kirigami.Units.iconSizes.small
                        height: width
                        radius: width / 2
                        color: "#aa000000"

                        Kirigami.Icon {
                            anchors.fill: parent
                            anchors.margins: 2
                            source: "tabler-chevron-down"
                            isMask: true
                            color: "white"
                        }
                    }
                }

                DropArea {
                    id: pictureDrop

                    anchors.fill: parent
                    onEntered: drag => drag.accepted = drag.hasUrls
                    onDropped: drop => root.useImageFile(drop.urls[0])
                }

                QQC2.Menu {
                    id: pictureMenu

                    QQC2.MenuItem {
                        text: i18nc("@action:inmenu", "Choose Icon…")
                        icon.name: "tabler-icons"
                        onTriggered: iconDialog.open()
                    }
                    QQC2.MenuItem {
                        text: i18nc("@action:inmenu", "Choose File…")
                        icon.name: "tabler-photo"
                        onTriggered: fileDialog.open()
                    }
                    QQC2.MenuItem {
                        text: i18nc("@action:inmenu", "Use Original Picture")
                        icon.name: "tabler-restore"
                        enabled: root.editor.hasOwnImage
                        onTriggered: root.editor.resetImage()
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 34
                spacing: Kirigami.Units.smallSpacing

                Kirigami.FormLayout {
                    id: lookForm

                    // Pages of plugins have their own layout, with fields that start further left.
                    Layout.fillWidth: !pageLoader.visible
                    Layout.leftMargin: pageLoader.visible ? Math.round(Kirigami.Units.gridUnit * 3.3) : 0
                    wideMode: true
                    // Lines the labels up with those of the action below.
                    twinFormLayouts: settingsLoader.item ? [settingsLoader.item] : []

                    QQC2.ComboBox {
                        objectName: "stateBox"
                        Kirigami.FormData.label: i18nc("@label:listbox state of the key", "State:")
                        visible: root.editor.stateNames.length > 1
                        model: root.editor.stateNames
                        currentIndex: root.editor.stateIndex
                        onActivated: index => root.editor.stateIndex = index
                    }

                    RowLayout {
                        Kirigami.FormData.label: i18nc("@label:textbox", "Title:")
                        Layout.fillWidth: true
                        visible: !root.isStep
                        enabled: root.editor.titleEditable
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.TextArea {
                            id: titleField

                            objectName: "titleField"
                            Layout.fillWidth: true
                            Layout.minimumWidth: Kirigami.Units.gridUnit * 12
                            wrapMode: TextEdit.NoWrap
                            placeholderText: root.editor.titleEditable ? i18nc("@info:placeholder", "Set by the action") : i18nc("@info:placeholder", "This action sets its own title")
                            KeyNavigation.priority: KeyNavigation.BeforeItem
                            KeyNavigation.tab: titleStyle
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

                        QQC2.ToolButton {
                            id: titleStyle

                            objectName: "titleStyle"
                            Layout.alignment: Qt.AlignTop
                            text: i18nc("@action:button", "Title Style")
                            icon.name: "tabler-typography"
                            display: QQC2.AbstractButton.IconOnly
                            down: pressed || stylePopup.visible
                            Accessible.role: Accessible.ButtonMenu
                            onClicked: stylePopup.open()

                            QQC2.ToolTip.text: text
                            QQC2.ToolTip.visible: hovered && !stylePopup.visible
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                            TitleStylePopup {
                                id: stylePopup

                                editor: root.editor
                                x: titleStyle.width - width
                                y: titleStyle.height
                            }
                        }
                    }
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
                        onLoaded: {
                            item.settings = Qt.binding(() => root.editor.settings);
                            item.wideMode = true;
                            item.twinFormLayouts = [lookForm];
                        }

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

            Item {
                Layout.fillWidth: true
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
        onAccepted: root.useImageFile(selectedFile)
    }
}
