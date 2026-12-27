// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** All available actions. Drag one onto a key, or double-click to put it on the selected key. */
Rectangle {
    id: root

    required property DragItem dragItem

    /** An action was double-clicked while the steps of a key are open. */
    signal stepRequested(string action)

    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark

    color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", dark ? 0.15 : 0.03)

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Kirigami.SearchField {
            objectName: "actionSearch"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            placeholderText: i18nc("@info:placeholder", "Search actions…")
            onTextChanged: App.actions.filterText = text
        }

        Kirigami.Separator {
            Layout.fillWidth: true
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            padding: 0
            clip: true

            ListView {
                id: list

                objectName: "actionList"
                model: App.actions

                // Dragging moves actions, not the list. Qt before 6.9 cannot be told so.
                Component.onCompleted: {
                    if ("acceptedButtons" in list) {
                        list["acceptedButtons"] = Qt.NoButton;
                    }
                }

                delegate: QQC2.ItemDelegate {
                    id: item

                    required property int index
                    required property string group
                    required property bool isCategory
                    required property bool expanded
                    required property string uuid
                    required property string name
                    required property string tooltip
                    required property var image
                    required property bool isDeckApp
                    /** The deck has too few keys for it. */
                    readonly property bool tooLarge: isDeckApp && !App.fitsDeckApps

                    /** It was dragged, and the pointer or the focus did not come back since. Whatever
                        the release after a drag leaves behind must not light it up. */
                    property bool dragged: false
                    readonly property bool lit: hovered && !dragged

                    function use(): void {
                        if (isCategory) {
                            App.actions.toggle(group);
                        } else if (tooLarge) {
                            return;
                        } else if (App.editor.stepsOpen) {
                            root.stepRequested(uuid);
                        } else if (App.editor.key >= 0 && !App.editor.occupied) {
                            App.assign(App.editor.key, uuid);
                        }
                    }

                    objectName: isCategory ? "category:" + group : "action:" + uuid
                    width: ListView.view.width
                    height: Math.round(Kirigami.Units.gridUnit * (isCategory ? 2.5 : 2.1))
                    topInset: 0
                    bottomInset: 0
                    leftInset: 0
                    rightInset: 0
                    topPadding: 0
                    bottomPadding: 0
                    leftPadding: Kirigami.Units.largeSpacing + (isCategory ? 0 : Kirigami.Units.iconSizes.small + Kirigami.Units.smallSpacing)
                    rightPadding: Kirigami.Units.largeSpacing
                    text: name
                    Accessible.name: tooLarge ? i18nc("@item name of an action", "%1, Deck App, not for this deck", name) : isDeckApp ? i18nc("@item name of an action, and that it is a deck app", "%1, Deck App", name) : name
                    Accessible.role: isCategory ? Accessible.Button : Accessible.ListItem
                    onHoveredChanged: {
                        if (hovered) {
                            dragged = false;
                        }
                    }
                    onActiveFocusChanged: {
                        if (activeFocus) {
                            dragged = false;
                        }
                    }
                    Keys.onReturnPressed: use()
                    Keys.onSpacePressed: use()
                    onClicked: {
                        ListView.view.currentIndex = index;
                        if (isCategory) {
                            use();
                        }
                    }
                    onDoubleClicked: {
                        if (!isCategory) {
                            use();
                        }
                    }

                    QQC2.ToolTip.text: isDeckApp ? tooltip + "\n" + tag.explanation : tooltip
                    QQC2.ToolTip.visible: lit && tooltip.length > 0
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    background: Rectangle {
                        color: item.isCategory ? "transparent" : Kirigami.ColorUtils.linearInterpolation(root.color, "black", root.dark ? 0.25 : 0.04)

                        Rectangle {
                            anchors.fill: parent
                            color: Qt.alpha(Kirigami.Theme.textColor, item.dragged ? 0 : item.pressed ? 0.1 : item.hovered || (item.ListView.isCurrentItem && item.activeFocus) ? 0.06 : 0)
                        }
                        Kirigami.Separator {
                            anchors {
                                left: parent.left
                                right: parent.right
                                bottom: parent.bottom
                            }
                            visible: item.isCategory
                            opacity: 0.6
                        }
                    }

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Icon {
                            visible: item.isCategory
                            source: item.expanded ? "tabler-chevron-down" : "tabler-chevron-right"
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: implicitWidth
                        }
                        KeyImage {
                            // Large, because the pictures have the empty margin of a key around them.
                            implicitWidth: root.dark ? Kirigami.Units.iconSizes.medium : Kirigami.Units.iconSizes.smallMedium + 4
                            implicitHeight: implicitWidth
                            image: item.image
                            // The pictures are made for black keys.
                            backdrop: root.dark ? "transparent" : "black"
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: item.name
                            font.bold: item.isCategory
                            opacity: item.tooLarge ? 0.45 : item.isCategory || item.lit ? 1 : 0.8
                            elide: Text.ElideRight
                        }
                        DeckAppTag {
                            id: tag

                            visible: item.isDeckApp
                            explained: false
                        }
                    }

                    DragHandler {
                        id: drag

                        enabled: !item.isCategory && !item.tooLarge
                        target: null
                        onActiveChanged: {
                            if (active) {
                                item.dragged = true;
                                root.dragItem.begin(item.image, item.uuid, -1);
                            } else {
                                root.dragItem.finish();
                            }
                        }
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
}
