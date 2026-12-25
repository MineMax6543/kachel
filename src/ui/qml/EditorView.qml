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

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            DeckHeader {
                Layout.fillWidth: true
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: Kirigami.Units.gridUnit * 12

                DeckGrid {
                    objectName: "deckGrid"
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing * 2
                    dragItem: dragItem
                    onRemoveRequested: key => root.removeKey(key)
                }
            }

            PageBar {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }

            KeyInspector {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 15
                onRemoveRequested: root.removeKey(App.editor.key)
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
            icon.name: "edit-delete"
            onTriggered: {
                App.clearKey(folderPrompt.key);
                folderPrompt.close();
            }
        }
    }
}
