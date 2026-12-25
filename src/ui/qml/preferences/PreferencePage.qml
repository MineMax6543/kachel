// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** A page of the settings window: cards below each other, or a hint if they need a deck. */
QQC2.ScrollView {
    id: root

    default property alias cards: column.data
    property bool needsDeck: false

    // The window decides, not the cards. Their width depends on this one.
    implicitWidth: 0
    implicitHeight: 0
    contentWidth: availableWidth
    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

    ColumnLayout {
        id: column

        width: root.availableWidth
        spacing: 0
        visible: !root.needsDeck || App.hasDeck
    }

    Kirigami.PlaceholderMessage {
        parent: root
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 6
        visible: root.needsDeck && !App.hasDeck
        icon.name: "tabler-layout-grid"
        text: App.problemTitle
        explanation: App.problemText
    }
}
