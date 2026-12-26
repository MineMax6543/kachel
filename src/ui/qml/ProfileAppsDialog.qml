// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The apps that bring up a profile. */
Kirigami.Dialog {
    id: root

    property string profileId
    readonly property var profile: App.profiles.find(profile => profile.id === profileId) ?? null

    function openFor(id: string): void {
        profileId = id;
        open();
    }

    title: i18nc("@title:window", "Apps for “%1”", profile?.name ?? "")
    preferredWidth: Kirigami.Units.gridUnit * 24
    preferredHeight: Kirigami.Units.gridUnit * 18
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Add App…")
        icon.name: "tabler-plus"
        onTriggered: picker.open()
    }

    ListView {
        id: list

        objectName: "profileApps"
        clip: true
        model: root.profile?.apps ?? []

        header: list.count > 0 ? hint : null

        Component {
            id: hint

            QQC2.Label {
                width: ListView.view.width
                padding: Kirigami.Units.largeSpacing
                text: i18n("The deck shows this profile while one of these apps is in front.")
                color: Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
            }
        }

        delegate: QQC2.ItemDelegate {
            id: item

            required property var modelData

            width: ListView.view.width
            hoverEnabled: false
            down: false

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Kirigami.Icon {
                    source: item.modelData.icon
                    implicitWidth: Kirigami.Units.iconSizes.medium
                    implicitHeight: implicitWidth
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: item.modelData.name
                    elide: Text.ElideRight
                }
                IconButton {
                    icon.name: "tabler-x"
                    text: i18nc("@action:button remove an app from a list", "Remove from List")
                    onClicked: App.removeProfileApp(root.profileId, item.modelData.id)
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            icon.name: "tabler-app-window"
            text: i18n("Not linked to any app")
            explanation: i18n("Add an app to show this profile automatically while that app is in front.")
        }
    }

    AppPicker {
        id: picker

        onPicked: appId => App.addProfileApp(root.profileId, appId)
    }
}
