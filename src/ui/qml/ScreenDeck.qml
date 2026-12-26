// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The deck in a small window above all others. Its keys only do things here, and cannot be changed. */
Window {
    id: root

    /** Moves and closes the window, see screendeck.h. */
    required property QtObject place

    readonly property int cellSize: Math.round(Kirigami.Units.gridUnit * 4)
    readonly property int spacing: Kirigami.Units.smallSpacing
    readonly property int firstDial: 1000

    title: i18nc("@title:window", "Deck")
    color: "transparent"
    flags: Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus
    width: Math.max(layout.implicitWidth + 2 * Kirigami.Units.largeSpacing, Kirigami.Units.gridUnit * 12)
    height: layout.implicitHeight + 2 * Kirigami.Units.largeSpacing

    Binding {
        target: App
        property: "onScreen"
        value: true
    }

    Rectangle {
        anchors.fill: parent
        radius: Kirigami.Units.cornerRadius * 2
        color: Kirigami.Theme.backgroundColor
        border.width: 1
        border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
    }

    DragHandler {
        id: drag

        target: null
        cursorShape: active ? Qt.ClosedHandCursor : Qt.ArrowCursor
        onCentroidChanged: {
            if (active) {
                root.place.drag(centroid.pressPosition, centroid.position);
            }
        }
        onActiveChanged: {
            if (!active) {
                root.place.drop();
            }
        }
    }

    ColumnLayout {
        id: layout

        anchors.centerIn: parent
        width: root.width - 2 * Kirigami.Units.largeSpacing
        spacing: root.spacing

        RowLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                text: App.viewName.length > 0 ? App.viewName : App.profileName
                textFormat: Text.PlainText
                elide: Text.ElideRight
                opacity: 0.8
            }
            IconButton {
                objectName: "closeScreenDeck"
                icon.name: "tabler-x"
                text: i18nc("@action:button", "Close")
                focusPolicy: Qt.NoFocus
                onClicked: root.place.close()
            }
        }

        Grid {
            Layout.alignment: Qt.AlignHCenter
            visible: App.hasDeck
            columns: Math.max(App.keys.columns, 1)
            spacing: root.spacing

            Repeater {
                model: App.keys

                delegate: ScreenKey {
                    objectName: "screenKey" + index
                    slot: index
                    width: root.cellSize
                    height: root.cellSize
                }
            }
        }

        Row {
            id: dialRow

            readonly property int dialWidth: Math.floor((Math.max(App.keys.columns, 1) * (root.cellSize + root.spacing) - root.spacing) / Math.max(dials.count, 1)) - root.spacing

            Layout.alignment: Qt.AlignHCenter
            visible: dials.count > 0
            spacing: root.spacing

            Repeater {
                id: dials

                model: App.dials

                delegate: ScreenKey {
                    objectName: "screenDial" + index
                    slot: root.firstDial + index
                    width: dialRow.dialWidth
                    height: Math.round(width / 2)
                    onTurned: ticks => App.turnDial(slot, ticks)
                }
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !App.hasDeck
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: i18n("No deck is connected")
        }
    }
}
