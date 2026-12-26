// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The keys of the deck, laid out as on the device. */
Item {
    id: root

    required property DragItem dragItem

    signal removeRequested(int key)

    /** An action shows its own keys, which can be pressed but not changed. */
    readonly property bool inView: App.viewName.length > 0
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    readonly property int columns: Math.max(App.keys.columns, 1)
    readonly property int rows: Math.max(App.keys.rows, 1)
    /** From the left edge of the window to the outline of the first key. */
    readonly property int margin: x + grid.x + Math.round(cellSize * 0.08)
    readonly property int cellSize: Math.floor(Math.min(width / columns, height / rows, Kirigami.Units.gridUnit * 7))

    GridView {
        id: grid

        objectName: "grid"
        anchors.centerIn: parent
        width: root.cellSize * root.columns
        height: root.cellSize * root.rows
        cellWidth: root.cellSize
        cellHeight: root.cellSize
        interactive: false
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: App.keys

        // Not a binding: the view changes its index by itself, for example with the arrow keys.
        Component.onCompleted: currentIndex = App.editor.key
        onCurrentIndexChanged: App.editor.key = currentIndex

        Connections {
            target: App.editor

            function onKeyChanged(): void {
                grid.currentIndex = App.editor.key;
            }
        }

        Keys.onPressed: event => {
            if (root.inView) {
                if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Escape) {
                    App.closeView();
                    event.accepted = true;
                }
                return;
            }
            const occupied = App.editor.occupied;
            if (event.key === Qt.Key_Delete && occupied) {
                root.removeRequested(App.editor.key);
            } else if (event.matches(StandardKey.Copy) && occupied) {
                App.copyKey(App.editor.key);
            } else if (event.matches(StandardKey.Paste) && App.canPaste && App.editor.key >= 0) {
                App.pasteKey(App.editor.key);
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                App.openKey(App.editor.key);
            } else if (event.key === Qt.Key_Backspace && App.inFolder) {
                App.leaveFolder();
            } else {
                return;
            }
            event.accepted = true;
        }

        delegate: Item {
            id: cell

            required property int index
            required property var image
            required property bool occupied
            required property string name
            required property bool isFolder
            required property bool hasSteps
            required property bool opensView

            readonly property bool selected: GridView.isCurrentItem && !root.inView

            objectName: "key" + index
            width: grid.cellWidth
            height: grid.cellHeight

            Accessible.role: Accessible.Button
            Accessible.name: i18nc("@info:whatsthis column, row, content", "Column %1, row %2: %3", index % root.columns + 1, Math.floor(index / root.columns) + 1, name)
            Accessible.selected: selected

            Rectangle {
                id: frame

                readonly property color neutral: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, hover.hovered ? 0.4 : 0.2)

                anchors.fill: parent
                anchors.margins: Math.round(cell.width * 0.08)
                radius: width * 0.18
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", root.dark ? 0.25 : 0.06)
                border.width: Math.max(2, Math.round(width * 0.035))
                border.color: dropArea.containsDrag ? Kirigami.Theme.positiveTextColor : cell.selected ? Kirigami.Theme.highlightColor : neutral

                KeyImage {
                    anchors.fill: parent
                    anchors.margins: frame.border.width
                    visible: cell.occupied
                    roundness: 0.155
                    image: cell.image
                    opacity: dragHandler.active ? 0.4 : 1
                }
            }

            HoverHandler {
                id: hover
            }

            TapHandler {
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onTapped: (point, button) => {
                    if (root.inView) {
                        if (button === Qt.LeftButton) {
                            App.pressKey(cell.index);
                        }
                        return;
                    }
                    App.editor.key = cell.index;
                    grid.forceActiveFocus(Qt.MouseFocusReason);
                    if (button === Qt.RightButton) {
                        menu.popup();
                    }
                }
                onDoubleTapped: (point, button) => {
                    if (button === Qt.LeftButton && !root.inView) {
                        App.openKey(cell.index);
                    }
                }
            }

            DragHandler {
                id: dragHandler

                target: null
                enabled: cell.occupied && !root.inView
                onActiveChanged: active ? root.dragItem.begin(cell.image, "", cell.index) : root.dragItem.finish()
                onCentroidChanged: {
                    if (active) {
                        root.dragItem.moveTo(centroid.scenePosition);
                    }
                }
            }

            DropArea {
                id: dropArea

                anchors.fill: parent
                enabled: !root.inView
                onEntered: drag => {
                    // Besides actions and keys, picture files can be dropped on keys in use.
                    drag.accepted = drag.keys.includes("kachel") || (drag.hasUrls && cell.occupied && !/\.streamDeckPlugin$/i.test(drag.urls[0]));
                }
                onDropped: drop => {
                    App.editor.key = cell.index;
                    if (drop.hasUrls) {
                        App.editor.setImageFile(drop.urls[0]);
                    } else if (root.dragItem.fromKey >= 0) {
                        App.move(root.dragItem.fromKey, cell.index);
                    } else {
                        App.assign(cell.index, root.dragItem.action);
                    }
                    drop.accept();
                }
            }

            QQC2.Menu {
                id: menu

                QQC2.MenuItem {
                    text: cell.isFolder ? i18nc("@action:inmenu", "Open Folder") : cell.opensView ? i18nc("@action:inmenu", "Show on Deck") : i18nc("@action:inmenu", "Edit Actions")
                    icon.name: cell.isFolder ? "tabler-folder-open" : cell.opensView ? "tabler-device-desktop-analytics" : "tabler-list-check"
                    visible: cell.isFolder || cell.hasSteps || cell.opensView
                    height: visible ? implicitHeight : 0
                    onTriggered: App.openKey(cell.index)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Copy")
                    icon.name: "tabler-copy"
                    enabled: cell.occupied && !cell.isFolder
                    onTriggered: App.copyKey(cell.index)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Paste")
                    icon.name: "tabler-clipboard"
                    enabled: App.canPaste
                    onTriggered: App.pasteKey(cell.index)
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Delete")
                    icon.name: "tabler-trash"
                    enabled: cell.occupied
                    onTriggered: root.removeRequested(cell.index)
                }
            }
        }
    }
}
