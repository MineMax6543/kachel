// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The picture that follows the pointer while an action or a key is dragged. */
Item {
    id: root

    property string action
    property int fromKey: -1
    /** The context of the step that is moved. */
    property string step

    function begin(image: var, action: string, fromKey: int): void {
        root.action = action;
        root.fromKey = fromKey;
        root.step = "";
        picture.image = image;
        Drag.active = true;
    }

    function beginStep(image: var, context: string): void {
        begin(image, "", -1);
        step = context;
    }

    function moveTo(scenePosition: point): void {
        const position = parent.mapFromItem(null, scenePosition.x, scenePosition.y);
        x = position.x - width / 2;
        y = position.y - height / 2;
    }

    function finish(): void {
        Drag.drop();
        Drag.active = false;
    }

    parent: QQC2.Overlay.overlay
    width: Kirigami.Units.gridUnit * 4
    height: width
    visible: Drag.active
    opacity: 0.85

    Drag.keys: ["kachel"]
    Drag.hotSpot: Qt.point(width / 2, height / 2)

    KeyImage {
        id: picture

        anchors.fill: parent
    }
}
