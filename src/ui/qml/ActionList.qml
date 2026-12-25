// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** All available actions. Drag one onto a key, or double-click to put it on the selected key. */
ColumnLayout {
    id: root

    required property DragItem dragItem

    spacing: 0

    RowLayout {
        Layout.margins: Kirigami.Units.smallSpacing
        spacing: Kirigami.Units.smallSpacing

        Kirigami.SearchField {
            objectName: "actionSearch"
            Layout.fillWidth: true
            placeholderText: i18nc("@info:placeholder", "Search actions…")
            onTextChanged: App.actions.filterText = text
        }
        IconButton {
            objectName: "pluginsButton"
            icon.name: "plugins"
            text: i18nc("@action:button", "Manage Plugins")
            onClicked: pluginsDialog.open()
        }
    }

    PluginsDialog {
        id: pluginsDialog
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    QQC2.ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true

        ListView {
            id: list

            objectName: "actionList"
            model: App.actions
            acceptedButtons: Qt.NoButton // dragging moves actions, not the list
            section.property: "category"
            section.delegate: Kirigami.ListSectionHeader {
                required property string section

                width: ListView.view.width
                text: section
            }

            delegate: QQC2.ItemDelegate {
                id: item

                required property int index
                required property string uuid
                required property string name
                required property string tooltip
                required property var image

                function assign(): void {
                    if (App.editor.key >= 0 && !App.editor.occupied) {
                        App.assign(App.editor.key, uuid);
                    }
                }

                objectName: "action:" + uuid
                width: ListView.view.width
                text: name
                highlighted: ListView.isCurrentItem && activeFocus
                Keys.onReturnPressed: assign()
                onDoubleClicked: assign()
                onClicked: ListView.view.currentIndex = index

                QQC2.ToolTip.text: tooltip
                QQC2.ToolTip.visible: hovered && tooltip.length > 0 && !drag.active
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing

                    KeyImage {
                        implicitWidth: Kirigami.Units.iconSizes.medium
                        implicitHeight: implicitWidth
                        image: item.image
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: item.name
                        elide: Text.ElideRight
                    }
                }

                DragHandler {
                    id: drag

                    target: null
                    onActiveChanged: active ? root.dragItem.begin(item.image, item.uuid, -1) : root.dragItem.finish()
                    onCentroidChanged: {
                        if (active) {
                            root.dragItem.moveTo(centroid.scenePosition);
                        }
                    }
                }
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: list.count === 0
                text: i18n("No matching actions")
            }
        }
    }
}
