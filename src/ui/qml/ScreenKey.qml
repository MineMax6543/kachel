// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** A key or dial of the deck on the screen, which is pressed for as long as the button is held. */
Item {
    id: root

    required property int slot
    required property int index
    required property var image
    required property bool occupied
    required property string name

    /** The wheel was used, in steps of a dial. */
    signal turned(int ticks)

    readonly property bool usable: occupied || App.viewName.length > 0

    Accessible.role: Accessible.Button
    Accessible.name: name
    Accessible.onPressAction: App.pressKey(slot)

    Rectangle {
        anchors.fill: parent
        radius: height * 0.15
        color: root.occupied ? "black" : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, "black", 0.2)
        border.width: area.containsMouse && root.usable ? 2 : 1
        border.color: area.containsMouse && root.usable ? Kirigami.Theme.highlightColor : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
        scale: area.pressed && root.usable ? 0.94 : 1

        KeyImage {
            anchors.fill: parent
            anchors.margins: 2
            visible: root.occupied || (App.hasBackground && root.slot < 1000)
            roundness: 0.14 * height / width
            image: root.image
        }
    }

    MouseArea {
        id: area

        /** The key that is down, because the page can change in the meantime. */
        property bool down: false

        function release(): void {
            if (down) {
                down = false;
                App.holdKey(root.slot, false);
            }
        }

        anchors.fill: parent
        hoverEnabled: true
        // An empty key moves the window like the space around it.
        enabled: root.usable || down
        preventStealing: true
        onPressed: {
            down = true;
            App.holdKey(root.slot, true);
        }
        onReleased: release()
        onCanceled: release()
        Component.onDestruction: release()
        onWheel: wheel => {
            const ticks = Math.trunc((wheel.angleDelta.y || wheel.angleDelta.x) / 120);
            if (ticks !== 0) {
                root.turned(ticks);
            }
        }
    }
}
