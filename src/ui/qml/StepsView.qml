// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The actions that a key is made of, in place of the deck. */
Item {
    id: root

    required property DragItem dragItem

    readonly property KeyEditor editor: App.editor
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    /** Adds an action to the list with the selected one, or to the first list. */
    function add(action: string): void {
        const lane = editor.lanes.findIndex(lane => lane.steps.some(step => step.context === editor.step));
        insert(Math.max(lane, 0), action, -1);
    }

    function insert(lane: int, action: string, position: int): void {
        if (!editor.addStep(lane, action, position)) {
            applicationWindow().showPassiveNotification(i18n("This action cannot be part of another one."));
        }
    }

    /** Puts what was dragged into a list, at the end for a position of -1. */
    function accept(lane: int, position: int): void {
        const end = editor.lanes[lane].steps.length;
        // By name, because the list is made anew before the end of this function.
        const item = dragItem;
        const target = position < 0 ? end : position;
        if (item.step.length > 0) {
            editor.moveStep(item.step, lane, target);
        } else if (item.action.length > 0) {
            insert(lane, item.action, target);
        }
    }

    onVisibleChanged: {
        if (visible) {
            forceActiveFocus();
        }
    }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Delete && editor.step.length > 0) {
            editor.removeStep(editor.step);
        } else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Backspace) {
            editor.stepsOpen = false;
        } else {
            return;
        }
        event.accepted = true;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing

            QQC2.Button {
                objectName: "closeSteps"
                icon.name: "tabler-chevron-left"
                text: i18nc("@action:button", "Back to the Deck")
                onClicked: root.editor.stepsOpen = false
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: i18n("Drag actions here from the list on the right.")
                opacity: 0.7
                elide: Text.ElideRight
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Kirigami.Units.largeSpacing

            Repeater {
                model: root.visible ? root.editor.lanes.length : 0

                delegate: Rectangle {
                    id: lane

                    required property int index
                    readonly property var content: root.editor.lanes[index] ?? ({
                            "name": "",
                            "hint": "",
                            "steps": []
                        })

                    objectName: "lane" + index
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.preferredWidth: 1 // all the same
                    radius: Kirigami.Units.cornerRadius
                    color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", root.dark ? 0.15 : 0.04)
                    border.width: 1
                    border.color: endDrop.containsDrag ? Kirigami.Theme.positiveTextColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.15)

                    DropArea {
                        id: endDrop

                        objectName: "laneDrop" + lane.index
                        anchors.fill: parent
                        keys: ["kachel"]
                        onDropped: drop => {
                            drop.accept();
                            root.accept(lane.index, -1);
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Kirigami.Units.largeSpacing
                        spacing: Kirigami.Units.smallSpacing

                        QQC2.Label {
                            Layout.fillWidth: true
                            text: lane.content.name
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: lane.content.hint
                            font: Kirigami.Theme.smallFont
                            opacity: 0.7
                            elide: Text.ElideRight
                        }

                        QQC2.ScrollView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.topMargin: Kirigami.Units.smallSpacing
                            contentWidth: availableWidth
                            clip: true

                            // Not a list view: that would jump to the top with every change.
                            Column {
                                width: parent.width
                                spacing: 2

                                Repeater {
                                    model: lane.content.steps

                                    delegate: StepRow {}
                                }
                            }
                        }

                        QQC2.ToolButton {
                            objectName: "addDelay" + lane.index
                            visible: lane.content.steps.length > 0
                            icon.name: "tabler-clock-pause"
                            text: i18nc("@action:button", "Add Delay")
                            onClicked: root.insert(lane.index, "kachel.multi.delay", -1)
                        }
                    }

                    component StepRow: QQC2.ItemDelegate {
                        id: step

                        required property int index
                        required property var modelData
                        readonly property bool selected: modelData.context === root.editor.step

                        objectName: "step" + lane.index + ":" + index
                        width: parent?.width ?? 0
                        height: Math.round(Kirigami.Units.gridUnit * 2.2)
                        topInset: 0
                        bottomInset: 0
                        leftInset: 0
                        rightInset: 0
                        padding: Kirigami.Units.smallSpacing
                        opacity: drag.active ? 0.4 : 1
                        text: modelData.name
                        Accessible.name: modelData.name
                        highlighted: selected
                        onClicked: root.editor.step = modelData.context
                        Keys.onDeletePressed: root.editor.removeStep(modelData.context)

                        background: Rectangle {
                            radius: Kirigami.Units.cornerRadius
                            color: step.selected ? Qt.alpha(Kirigami.Theme.highlightColor, 0.3) : Qt.alpha(Kirigami.Theme.textColor, step.hovered || step.visualFocus ? 0.1 : 0.05)

                            Rectangle {
                                width: parent.width
                                height: 2
                                y: -2
                                visible: stepDrop.containsDrag
                                color: Kirigami.Theme.positiveTextColor
                            }
                        }

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing

                            KeyImage {
                                id: picture

                                implicitWidth: Kirigami.Units.iconSizes.medium
                                implicitHeight: implicitWidth
                                image: step.modelData.image
                                backdrop: root.dark ? "transparent" : "black"
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: step.modelData.name
                                textFormat: Text.PlainText
                                color: step.modelData.missing ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.textColor
                                elide: Text.ElideRight
                            }
                            IconButton {
                                objectName: "removeStep" + lane.index + ":" + step.index
                                visible: step.hovered || step.selected || step.visualFocus
                                icon.name: "tabler-trash"
                                text: i18nc("@action:button", "Remove This Action")
                                onClicked: root.editor.removeStep(step.modelData.context)
                            }
                        }

                        DropArea {
                            id: stepDrop

                            anchors.fill: parent
                            keys: ["kachel"]
                            onDropped: drop => {
                                drop.accept();
                                // Counted without the one that moves.
                                const from = lane.content.steps.findIndex(other => other.context === root.dragItem.step);
                                root.accept(lane.index, from >= 0 && from < step.index ? step.index - 1 : step.index);
                            }
                        }

                        DragHandler {
                            id: drag

                            target: null
                            onActiveChanged: active ? root.dragItem.beginStep(picture.image, step.modelData.context) : root.dragItem.finish()
                            onCentroidChanged: {
                                if (active) {
                                    root.dragItem.moveTo(centroid.scenePosition);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
