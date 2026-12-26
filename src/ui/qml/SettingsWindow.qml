// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Everything that is not about single keys, in a window of its own. */
Kirigami.ApplicationWindow {
    id: root

    readonly property var pages: [
        {
            name: "general",
            title: i18nc("@title settings page", "General"),
            icon: "tabler-adjustments",
            file: "preferences/GeneralPage.qml"
        },
        {
            name: "deck",
            title: i18nc("@title settings page", "Deck"),
            icon: "tabler-layout-grid",
            file: "preferences/DeckPage.qml"
        },
        {
            name: "profiles",
            title: i18nc("@title settings page", "Profiles"),
            icon: "tabler-stack-2",
            file: "preferences/ProfilesPage.qml"
        },
        {
            name: "screensaver",
            title: i18nc("@title settings page", "Screensaver"),
            icon: "tabler-moon",
            file: "preferences/ScreensaverPage.qml"
        },
        {
            name: "plugins",
            title: i18nc("@title settings page", "Plugins"),
            icon: "tabler-puzzle",
            file: "preferences/PluginsPage.qml"
        },
        {
            name: "about",
            title: i18nc("@title settings page", "About"),
            icon: "tabler-info-circle",
            file: "preferences/AboutPage.qml"
        }
    ]

    function open(page: string): void {
        const index = pages.findIndex(candidate => candidate.name === page);
        if (index >= 0) {
            list.currentIndex = index;
        }
        show();
        raise();
        requestActivate();
    }

    objectName: "settingsWindow"
    title: i18nc("@title:window", "Settings")
    visible: false
    width: Kirigami.Units.gridUnit * 46
    height: Kirigami.Units.gridUnit * 34
    minimumWidth: Kirigami.Units.gridUnit * 34
    minimumHeight: Kirigami.Units.gridUnit * 20

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None
    pageStack.initialPage: Kirigami.Page {
        padding: 0

        RowLayout {
            anchors.fill: parent
            spacing: 0

            QQC2.Pane {
                Layout.fillHeight: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 11
                padding: Kirigami.Units.smallSpacing
                Kirigami.Theme.colorSet: Kirigami.Theme.View
                Kirigami.Theme.inherit: false

                ListView {
                    id: list

                    anchors.fill: parent
                    spacing: Kirigami.Units.smallSpacing / 2
                    keyNavigationEnabled: true
                    activeFocusOnTab: true
                    model: root.pages

                    delegate: QQC2.ItemDelegate {
                        required property var modelData
                        required property int index

                        objectName: "settings:" + modelData.name
                        width: ListView.view.width
                        padding: Kirigami.Units.largeSpacing
                        text: modelData.title
                        icon.name: modelData.icon
                        highlighted: ListView.isCurrentItem
                        onClicked: list.currentIndex = index
                    }
                }
            }

            Kirigami.Separator {
                Layout.fillHeight: true
            }

            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: root.visible
                source: root.pages[list.currentIndex].file
            }
        }

        DropFiles {}

        InstallPrompts {
            active: root.visible
        }
        ImportReport {
            active: root.visible
        }
    }

    Shortcut {
        sequences: [StandardKey.Close, StandardKey.Cancel]
        onActivated: root.close()
    }
}
