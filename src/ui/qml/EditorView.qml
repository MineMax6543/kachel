// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The complete editor: deck in the middle, key settings below, actions on the right. */
Item {
    id: root

    function removeKey(key: int): void {
        const count = App.folderSize(key);
        if (count > 0) {
            folderPrompt.key = key;
            folderPrompt.count = count;
            folderPrompt.open();
        } else {
            App.clearKey(key);
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        QQC2.SplitView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Vertical
            handle: Rectangle {
                id: divider

                implicitHeight: 3
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", deckGrid.dark ? 0.35 : 0.12)

                Rectangle {
                    anchors.fill: parent
                    color: Kirigami.Theme.highlightColor
                    opacity: divider.QQC2.SplitHandle.pressed ? 1 : divider.QQC2.SplitHandle.hovered ? 0.6 : 0
                }

                // Easier to grab than it looks.
                containmentMask: Item {
                    y: -3
                    width: divider.width
                    height: divider.height + 6
                }
            }

            // Not a layout: the header follows the keys, which take the space that it leaves.
            Item {
                QQC2.SplitView.fillHeight: true
                QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 16

                DeckHeader {
                    id: header

                    anchors {
                        top: parent.top
                        topMargin: Kirigami.Units.gridUnit
                    }
                    x: deckGrid.margin
                    width: parent.width - 2 * deckGrid.margin
                }

                DeckGrid {
                    id: deckGrid

                    objectName: "deckGrid"
                    anchors {
                        top: header.bottom
                        bottom: pageBar.top
                        left: parent.left
                        right: parent.right
                        margins: Kirigami.Units.gridUnit
                        topMargin: Kirigami.Units.smallSpacing
                        bottomMargin: Kirigami.Units.largeSpacing
                    }
                    dragItem: dragItem
                    visible: !App.editor.stepsOpen
                    onRemoveRequested: key => root.removeKey(key)
                }

                StepsView {
                    id: stepsView

                    anchors {
                        top: header.bottom
                        bottom: parent.bottom
                        margins: Kirigami.Units.gridUnit
                        topMargin: Kirigami.Units.largeSpacing
                    }
                    x: header.x
                    width: header.width
                    visible: App.editor.stepsOpen
                    dragItem: dragItem
                }

                PageBar {
                    id: pageBar

                    visible: !App.editor.stepsOpen
                    anchors {
                        horizontalCenter: parent.horizontalCenter
                        bottom: parent.bottom
                        bottomMargin: Kirigami.Units.gridUnit
                    }
                }
            }

            KeyInspector {
                QQC2.SplitView.preferredHeight: Kirigami.Units.gridUnit * 16
                QQC2.SplitView.minimumHeight: Kirigami.Units.gridUnit * 9
                onRemoveRequested: App.editor.step.length > 0 ? App.editor.removeStep(App.editor.step) : root.removeKey(App.editor.key)
            }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
        }

        ActionList {
            Layout.fillWidth: false
            Layout.fillHeight: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 16
            dragItem: dragItem
            onStepRequested: action => stepsView.add(action)
        }
    }

    DragItem {
        id: dragItem

        objectName: "dragItem"
    }

    Kirigami.PromptDialog {
        id: folderPrompt

        property int key: -1
        property int count: 0

        title: i18nc("@title:window", "Delete Folder")
        subtitle: i18np("The folder contains one key. It will be deleted too.", "The folder contains %1 keys. They will be deleted too.", count)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Delete Folder")
            icon.name: "tabler-trash"
            onTriggered: {
                App.clearKey(folderPrompt.key);
                folderPrompt.close();
            }
        }
    }
}
