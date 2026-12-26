// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** A key, or the part of the strip above a dial. Shows it and lets it be changed. */
Item {
    id: cell

    required property DragItem dragItem
    /** The number on the deck, see DeckSlot. */
    required property int slot
    /** Whether an action covers the deck with keys that cannot be changed. */
    required property bool inView
    required property bool selected
    /** Read by screen readers before the content. */
    required property string place

    required property int index
    required property var image
    required property bool occupied
    required property string name
    required property bool isFolder
    required property bool hasSteps
    required property bool opensView

    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    /** Width of the empty space around the picture. */
    property int gap: Math.round(width * 0.08)

    /** Whether this is the strip above a dial, which has no picture behind it. */
    property bool wide: false

    signal chosen
    signal removeRequested

    Accessible.role: Accessible.Button
    Accessible.name: i18nc("@info:whatsthis place on the deck, content", "%1: %2", place, name)
    Accessible.selected: selected

    Rectangle {
        id: frame

        readonly property color neutral: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, hover.hovered ? 0.4 : 0.2)

        anchors.fill: parent
        anchors.margins: cell.gap
        radius: Math.min(width, height) * 0.18
        color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", cell.dark ? 0.25 : 0.06)
        border.width: Math.max(2, Math.round(Math.min(width, height) * 0.035))
        border.color: dropArea.containsDrag ? Kirigami.Theme.positiveTextColor : cell.selected ? Kirigami.Theme.highlightColor : neutral

        KeyImage {
            anchors.fill: parent
            anchors.margins: frame.border.width
            visible: cell.occupied || (App.hasBackground && !cell.wide)
            roundness: 0.155 * height / width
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
            if (cell.inView) {
                if (button === Qt.LeftButton) {
                    App.pressKey(cell.slot);
                }
                return;
            }
            App.editor.key = cell.slot;
            cell.chosen();
            if (button === Qt.RightButton) {
                menu.popup();
            }
        }
        onDoubleTapped: (point, button) => {
            if (button === Qt.LeftButton && !cell.inView) {
                App.openKey(cell.slot);
            }
        }
    }

    DragHandler {
        id: dragHandler

        target: null
        enabled: cell.occupied && !cell.inView
        onActiveChanged: active ? cell.dragItem.begin(cell.image, "", cell.slot) : cell.dragItem.finish()
        onCentroidChanged: {
            if (active) {
                cell.dragItem.moveTo(centroid.scenePosition);
            }
        }
    }

    DropArea {
        id: dropArea

        anchors.fill: parent
        enabled: !cell.inView
        onEntered: drag => {
            // Besides actions and keys, picture files can be dropped on keys in use.
            const source = cell.dragItem;
            const fits = source.fromKey >= 0 ? App.canMove(source.fromKey, cell.slot) : App.canAssign(cell.slot, source.action);
            drag.accepted = (drag.keys.includes("kachel") && fits) || (drag.hasUrls && cell.occupied && !/\.(streamDeck\w+|kachel(Plugin|Profile))$/i.test(drag.urls[0]));
        }
        onDropped: drop => {
            App.editor.key = cell.slot;
            if (drop.hasUrls) {
                App.editor.setImageFile(drop.urls[0]);
            } else if (cell.dragItem.fromKey >= 0) {
                App.move(cell.dragItem.fromKey, cell.slot);
            } else {
                App.assign(cell.slot, cell.dragItem.action);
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
            onTriggered: App.openKey(cell.slot)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Copy")
            icon.name: "tabler-copy"
            enabled: cell.occupied && !cell.isFolder
            onTriggered: App.copyKey(cell.slot)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Paste")
            icon.name: "tabler-clipboard"
            enabled: App.canPaste && App.canPasteOn(cell.slot)
            onTriggered: App.pasteKey(cell.slot)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Delete")
            icon.name: "tabler-trash"
            enabled: cell.occupied
            onTriggered: cell.removeRequested()
        }
    }
}
