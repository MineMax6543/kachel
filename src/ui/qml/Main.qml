// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

Kirigami.ApplicationWindow {
    id: root

    title: i18nc("@title:window", "Kachel")
    width: Kirigami.Units.gridUnit * 62
    height: Kirigami.Units.gridUnit * 44
    minimumWidth: Kirigami.Units.gridUnit * 44
    minimumHeight: Kirigami.Units.gridUnit * 32

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None
    pageStack.initialPage: Kirigami.Page {
        padding: 0

        EditorView {
            anchors.fill: parent
            visible: App.hasDeck
        }

        DropArea {
            anchors.fill: parent
            z: -1
            onEntered: drag => drag.accepted = drag.hasUrls && /\.streamDeck(Plugin|Profile|ProfilesBackup)$/i.test(drag.urls[0])
            onDropped: drop => {
                if (/Plugin$/i.test(drop.urls[0])) {
                    App.plugins.open(drop.urls[0]);
                } else {
                    App.importProfiles(drop.urls[0]);
                }
            }
        }

        InstallPrompts {}
        ImportReport {}

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 8
            visible: !App.hasDeck
            icon.name: "input-dialpad-symbolic"
            text: App.problemTitle
            explanation: App.problemText
        }
    }
}
