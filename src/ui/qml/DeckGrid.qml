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
    readonly property int firstDial: 1000
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    readonly property int columns: Math.max(App.keys.columns, 1)
    readonly property int rows: Math.max(App.keys.rows, 1)
    /** Dials are wider than high, and have a knob below their picture. */
    readonly property int dialWidth: dials.count > 0 ? Math.floor(cellSize * columns / dials.count) : 0
    readonly property int dialHeight: Math.round(dialWidth * 0.86)
    /** From the left edge of the window to the outline of the first key. */
    readonly property int margin: x + grid.x + Math.round(cellSize * 0.08)
    readonly property int cellSize: Math.floor(Math.min(width / columns, height / (rows + (App.dials.columns > 0 ? 0.86 * columns / App.dials.columns : 0)), Kirigami.Units.gridUnit * 7))

    function handleKey(event: var): void {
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
        } else if (event.matches(StandardKey.Paste) && App.canPaste && App.editor.key >= 0 && App.canPasteOn(App.editor.key)) {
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

    GridView {
        id: grid

        objectName: "grid"
        anchors {
            horizontalCenter: parent.horizontalCenter
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: -dials.height / 2
        }
        width: root.cellSize * root.columns
        height: root.cellSize * root.rows
        cellWidth: root.cellSize
        cellHeight: root.cellSize
        interactive: false
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: App.keys

        // Not a binding: the view changes its index by itself, for example with the arrow keys.
        Component.onCompleted: currentIndex = App.editor.isDial ? -1 : App.editor.key
        onCurrentIndexChanged: {
            if (currentIndex >= 0 || !App.editor.isDial) {
                App.editor.key = currentIndex;
            }
        }

        Connections {
            target: App.editor

            function onKeyChanged(): void {
                grid.currentIndex = App.editor.isDial ? -1 : App.editor.key;
                dials.currentIndex = App.editor.isDial ? App.editor.key - root.firstDial : -1;
            }
        }

        Keys.onPressed: event => root.handleKey(event)

        delegate: DeckCell {
            objectName: "key" + index
            width: grid.cellWidth
            height: grid.cellHeight
            dragItem: root.dragItem
            slot: index
            inView: root.inView
            selected: GridView.isCurrentItem && !root.inView
            place: i18nc("@info:whatsthis place of a key", "Column %1, row %2", index % root.columns + 1, Math.floor(index / root.columns) + 1)
            onChosen: grid.forceActiveFocus(Qt.MouseFocusReason)
            onRemoveRequested: root.removeRequested(slot)
        }
    }

    ListView {
        id: dials

        objectName: "dials"
        anchors {
            top: grid.bottom
            horizontalCenter: parent.horizontalCenter
        }
        width: root.dialWidth * count
        height: count > 0 ? root.dialHeight : 0
        visible: count > 0
        orientation: ListView.Horizontal
        interactive: false
        activeFocusOnTab: visible
        keyNavigationEnabled: true
        model: App.dials
        currentIndex: -1

        Component.onCompleted: currentIndex = App.editor.isDial ? App.editor.key - root.firstDial : -1
        onCurrentIndexChanged: {
            if (currentIndex >= 0) {
                App.editor.key = root.firstDial + currentIndex;
            }
        }

        Keys.onPressed: event => root.handleKey(event)

        delegate: Item {
            id: dial

            required property int index
            required property var image
            required property bool occupied
            required property string name
            required property bool isFolder
            required property bool hasSteps
            required property bool opensView
            readonly property bool selected: ListView.isCurrentItem

            width: root.dialWidth
            height: root.dialHeight

            DeckCell {
                id: strip

                objectName: "dial" + dial.index
                width: parent.width
                height: Math.round((width - 2 * gap) / 2) + 2 * gap
                gap: Math.round(root.cellSize * 0.08)
                dragItem: root.dragItem
                slot: root.firstDial + dial.index
                inView: false // dials go on
                wide: true
                selected: dial.selected
                place: i18nc("@info:whatsthis place of a dial, counted from the left", "Dial %1", dial.index + 1)
                index: dial.index
                image: dial.image
                occupied: dial.occupied
                name: dial.name
                isFolder: dial.isFolder
                hasSteps: dial.hasSteps
                opensView: dial.opensView
                onChosen: dials.forceActiveFocus(Qt.MouseFocusReason)
                onRemoveRequested: root.removeRequested(slot)
            }

            // The knob itself. Only the strip above it can show something.
            Rectangle {
                anchors {
                    top: strip.bottom
                    horizontalCenter: parent.horizontalCenter
                }
                height: Math.round(parent.height - strip.height - strip.gap)
                width: height
                radius: width / 2
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", root.dark ? 0.25 : 0.06)
                border.width: 2
                border.color: dial.selected ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)

                TapHandler {
                    onTapped: {
                        App.editor.key = strip.slot;
                        dials.forceActiveFocus(Qt.MouseFocusReason);
                    }
                }
            }
        }
    }
}
