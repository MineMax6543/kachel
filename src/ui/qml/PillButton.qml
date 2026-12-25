// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/** One part of the pill below the keys. Shows its icon, or its text if it has none. */
QQC2.AbstractButton {
    id: root

    property bool active: false
    property string tip

    implicitWidth: Math.max(Math.round(Kirigami.Units.gridUnit * 1.8), label.implicitWidth + Kirigami.Units.gridUnit)
    implicitHeight: Math.round(Kirigami.Units.gridUnit * 1.25)
    Accessible.name: tip

    QQC2.ToolTip.text: tip
    QQC2.ToolTip.visible: hovered && tip.length > 0
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    contentItem: Item {
        QQC2.Label {
            id: label

            anchors.centerIn: parent
            visible: root.icon.name.length === 0
            text: root.text
            color: root.active ? Kirigami.Theme.backgroundColor : Kirigami.Theme.textColor
        }
        Kirigami.Icon {
            anchors.centerIn: parent
            visible: root.icon.name.length > 0
            source: root.icon.name
            width: Kirigami.Units.iconSizes.small
            height: width
        }
    }

    background: Rectangle {
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, root.active ? 0.8 : root.down ? 0.2 : root.hovered ? 0.12 : 0)
        border.width: root.visualFocus ? 1 : 0
        border.color: Kirigami.Theme.focusColor
    }
}
