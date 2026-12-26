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
        text: root.editor.key < 0 ? i18n("Select a key to set it up.") : root.editor.isDial ? i18n("Drag an action from the list onto this dial.") : i18n("Drag an action from the list onto this key.")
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
                Layout.maximumWidth: Math.ceil(implicitWidth)
                elide: Text.ElideRight
                text: root.editor.actionName
            }
            DeckAppTag {
                visible: root.editor.isDeckApp
            }
            DeckAppTag {
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(implicitWidth)
                visible: root.editor.isDeckApp
                aboutSize: true
            }
            Item {
                Layout.fillWidth: true
            }
            IconButton {
                icon.name: "tabler-trash"
                text: root.isStep ? i18nc("@action:button", "Remove This Action") : root.editor.isDial ? i18nc("@action:button", "Remove from Dial") : i18nc("@action:button", "Remove from Key")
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

        Kirigami.InlineMessage {
            objectName: "deckTooSmall"
            Layout.fillWidth: true
            visible: root.editor.isDeckApp && !App.fitsDeckApps
            type: Kirigami.MessageType.Warning
            text: i18n("This deck has too few keys for deck apps. They need 5 × 3 keys or more, as on Stream Deck, XL and + XL.")
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.gridUnit * 2

            QQC2.AbstractButton {
                id: preview

                /** The strip above a dial. */
                readonly property bool wide: root.editor.isDial && !root.isStep

                objectName: "keyPicture"
                Layout.alignment: Qt.AlignTop
                implicitWidth: Kirigami.Units.gridUnit * (wide ? 8 : 5)
                implicitHeight: wide ? implicitWidth / 2 : implicitWidth
                Accessible.name: i18nc("@action:button", "Change Picture")
                Accessible.role: Accessible.ButtonMenu
                enabled: !root.isStep
                onClicked: pictureMenu.popup(preview, 0, height)

                QQC2.ToolTip.text: Accessible.name
                QQC2.ToolTip.visible: hovered && !pictureMenu.visible
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                background: Rectangle {
                    radius: height * 0.18
                    color: "black"
                    border.width: 3
                    border.color: pictureDrop.containsDrag ? Kirigami.Theme.positiveTextColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, preview.hovered || preview.visualFocus ? 0.45 : 0.25)
                }

                contentItem: Item {
                    KeyImage {
                        anchors.fill: parent
                        anchors.margins: 3
                        roundness: 0.155 * height / width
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
                        objectName: "openIconLibrary"
                        text: i18nc("@action:inmenu", "Icon Library…")
                        icon.name: "tabler-icons"
                        onTriggered: libraryDialog.open()
                    }
                    QQC2.MenuItem {
                        text: i18nc("@action:inmenu", "Desktop Icon…")
                        icon.name: "tabler-device-desktop"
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

                Repeater {
                    model: root.editor.dialHints

                    RowLayout {
                        id: hint

                        required property int index
                        required property string modelData

                        visible: modelData.length > 0
                        spacing: Kirigami.Units.smallSpacing
                        opacity: 0.8

                        Kirigami.Icon {
                            source: ["tabler-rotate-clockwise", "tabler-circle-arrow-down", "tabler-hand-finger", "tabler-hand-click"][hint.index] ?? ""
                            isMask: true
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: implicitWidth
                            Accessible.role: Accessible.Graphic
                            Accessible.name: [i18nc("what someone does with a dial", "Turn"), i18nc("what someone does with a dial", "Press"), i18nc("what someone does with a dial", "Touch"), i18nc("what someone does with a dial", "Touch and hold")][hint.index] ?? ""
                        }
                        QQC2.Label {
                            text: hint.modelData
                            textFormat: Text.PlainText
                            font: Kirigami.Theme.smallFont
                        }
                    }
                }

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

    IconLibraryDialog {
        id: libraryDialog

        parent: root.QQC2.Overlay.overlay
        onPicked: (pack, icon) => {
            if (!App.useLibraryIcon(pack, icon)) {
                applicationWindow().showPassiveNotification(i18n("This icon is damaged and cannot be used."));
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
