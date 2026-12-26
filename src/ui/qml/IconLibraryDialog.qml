// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Lets the user choose a picture from the icon packs, and add or remove packs. */
Kirigami.Dialog {
    id: root

    readonly property var current: App.icons.packs.find(pack => pack.id === App.icons.pack) ?? null

    signal picked(string pack, int icon)

    title: i18nc("@title:window", "Icon Library")
    preferredWidth: Kirigami.Units.gridUnit * 42
    preferredHeight: Kirigami.Units.gridUnit * 32
    standardButtons: Kirigami.Dialog.Cancel
    onAboutToShow: {
        search.text = "";
        App.icons.open();
    }
    onOpened: search.forceActiveFocus()

    ColumnLayout {
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing

            Kirigami.SearchField {
                id: search

                objectName: "iconSearch"
                Layout.fillWidth: true
                placeholderText: i18nc("@info:placeholder", "Search icons…")
                onTextChanged: App.icons.filterText = text
                Keys.onDownPressed: grid.forceActiveFocus()
            }
            QQC2.ComboBox {
                objectName: "iconPack"
                Layout.preferredWidth: Kirigami.Units.gridUnit * 13
                textRole: "name"
                valueRole: "id"
                model: App.icons.packs
                currentIndex: App.icons.packs.findIndex(pack => pack.id === App.icons.pack)
                onActivated: App.icons.pack = currentValue
                Accessible.name: i18nc("@label:listbox", "Icon pack")
            }
            IconButton {
                icon.name: "tabler-plus"
                text: i18nc("@action:button", "Add Icon Pack from File…")
                onClicked: fileDialog.open()
            }
            IconButton {
                objectName: "removeIconPack"
                icon.name: "tabler-trash"
                text: i18nc("@action:button", "Remove This Icon Pack")
                enabled: root.current?.own ?? false
                onClicked: removePrompt.open()
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            // Only decides how large the dialog is before it has a size.
            Layout.preferredHeight: Kirigami.Units.gridUnit * 24

            GridView {
                id: grid

                readonly property int columns: Math.max(1, Math.floor(width / (Kirigami.Units.gridUnit * 5.5)))

                objectName: "iconGrid"
                clip: true
                cellWidth: Math.floor(width / columns)
                cellHeight: Math.round(Kirigami.Units.gridUnit * 5.6)
                activeFocusOnTab: true
                keyNavigationEnabled: true
                model: App.icons
                reuseItems: true

                delegate: QQC2.AbstractButton {
                    id: tile

                    required property int index
                    required property int number
                    required property string name
                    required property string source

                    function pick(): void {
                        root.close();
                        root.picked(App.icons.pack, number);
                    }

                    objectName: "icon" + index
                    width: grid.cellWidth
                    height: grid.cellHeight
                    text: name
                    onClicked: pick()
                    Keys.onReturnPressed: pick()
                    Keys.onEnterPressed: pick()

                    QQC2.ToolTip.text: name
                    QQC2.ToolTip.visible: hovered && label.truncated
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    background: null
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing

                        // As on the deck, where dark icons are hard to see.
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: Kirigami.Units.gridUnit * 3.6
                            implicitHeight: implicitWidth
                            radius: width * 0.13
                            color: "black"
                            border.width: 2
                            border.color: tile.hovered || (tile.GridView.isCurrentItem && grid.activeFocus) ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.15)

                            Image {
                                anchors.fill: parent
                                anchors.margins: 2
                                asynchronous: true
                                source: tile.source
                                sourceSize: Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio))
                            }
                        }
                        QQC2.Label {
                            id: label

                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: tile.name
                            textFormat: Text.PlainText
                            font: Kirigami.Theme.smallFont
                            elide: Text.ElideRight
                        }
                    }
                }

                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    visible: grid.count === 0
                    icon.name: "tabler-icons"
                    text: App.icons.packs.length === 0 ? i18n("There are no icon packs. Add one with the plus sign.") : i18n("No icon has this name")
                }
            }
        }
        Kirigami.Separator {
            Layout.fillWidth: true
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            horizontalAlignment: Text.AlignHCenter
            visible: root.current !== null
            text: root.current?.author ? i18np("One icon by %2", "%1 icons by %2", root.current.icons, root.current.author) : i18np("One icon", "%1 icons", root.current?.icons ?? 0)
            textFormat: Text.PlainText
            font: Kirigami.Theme.smallFont
            opacity: 0.7
            elide: Text.ElideRight
        }
    }

    Dialogs.FileDialog {
        id: fileDialog

        title: i18nc("@title:window", "Add Icon Pack")
        nameFilters: [i18n("Icon packs (%1)", "*.streamDeckIconPack")]
        onAccepted: App.addIconPack(selectedFile)
    }

    Kirigami.PromptDialog {
        id: removePrompt

        title: i18nc("@title:window", "Remove Icon Pack")
        subtitle: i18n("“%1” is deleted from this computer. Keys that use its icons keep them.", root.current?.name ?? "")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Remove")
            icon.name: "tabler-trash"
            onTriggered: {
                App.icons.remove(App.icons.pack);
                removePrompt.close();
            }
        }
    }
}
