// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/** A tool button that shows only its icon and has its text as tooltip. */
QQC2.ToolButton {
    id: root

    /** Whether the button shows a choice instead of just doing something. */
    property bool toggle: false
    /** Shown as pressed in. Follows this value alone, not the clicks. */
    property bool active: false

    display: QQC2.AbstractButton.IconOnly
    checkable: toggle
    checked: active
    onActiveChanged: checked = active
    onCheckedChanged: {
        if (checked !== active) {
            checked = active;
        }
    }

    QQC2.ToolTip.text: text
    QQC2.ToolTip.visible: hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
}
