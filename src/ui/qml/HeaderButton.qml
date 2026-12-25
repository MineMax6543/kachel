// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** Text that opens a menu. */
QQC2.AbstractButton {
    id: root

    /** The menu this opens, or null if there is nothing to choose. */
    property QQC2.Menu menu: null

    padding: Kirigami.Units.smallSpacing
    focusPolicy: menu ? Qt.StrongFocus : Qt.NoFocus
    Accessible.role: menu ? Accessible.ButtonMenu : Accessible.StaticText
    onClicked: menu?.popup(root, 0, height)

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing

        QQC2.Label {
            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
            text: root.text
            font: root.font
            elide: Text.ElideRight
            color: Kirigami.Theme.textColor
        }
        Kirigami.Icon {
            visible: root.menu !== null
            source: "tabler-chevron-down"
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
        }
    }

    background: Rectangle {
        radius: Kirigami.Units.cornerRadius
        color: Qt.alpha(Kirigami.Theme.textColor, !root.menu ? 0 : root.down || root.menu.visible ? 0.16 : root.hovered || root.visualFocus ? 0.08 : 0)
    }
}
