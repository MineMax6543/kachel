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

    Connections {
        target: App

        function onSettingsRequested(page: string): void {
            settingsWindow.open(page);
        }
    }

    SettingsWindow {
        id: settingsWindow

        transientParent: root
    }

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None
    pageStack.initialPage: Kirigami.Page {
        padding: 0

        EditorView {
            anchors.fill: parent
            visible: App.hasDeck
        }

        DropFiles {}

        InstallPrompts {
            active: !settingsWindow.visible
        }
        ImportReport {
            active: !settingsWindow.visible
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 8
            visible: !App.hasDeck
            icon.name: "tabler-layout-grid"
            text: App.problemTitle
            explanation: App.problemText
            helpfulAction: Kirigami.Action {
                text: i18nc("@action:button", "Settings…")
                icon.name: "tabler-settings"
                onTriggered: App.showSettings()
            }
        }
    }
}
