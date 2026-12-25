// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The installed plugins, and what to do with them. */
Kirigami.Dialog {
    id: root

    title: i18nc("@title:window", "Plugins")
    preferredWidth: Kirigami.Units.gridUnit * 34
    preferredHeight: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Install from File…")
        icon.name: "list-add"
        onTriggered: fileDialog.open()
    }

    ListView {
        id: list

        objectName: "pluginList"
        clip: true
        model: App.plugins.installed

        delegate: QQC2.ItemDelegate {
            id: item

            required property var modelData

            objectName: "plugin:" + modelData.uuid
            width: ListView.view.width
            hoverEnabled: false
            down: false

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                KeyImage {
                    implicitWidth: Kirigami.Units.iconSizes.large
                    implicitHeight: implicitWidth
                    image: item.modelData.image
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    QQC2.Label {
                        Layout.fillWidth: true
                        text: i18nc("name and version of a plugin", "%1 %2", item.modelData.name, item.modelData.version)
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: item.modelData.author.length > 0 ? i18nc("author and status of a plugin", "%1 – %2", item.modelData.author, item.modelData.statusText) : item.modelData.statusText
                        textFormat: Text.PlainText
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: item.modelData.problem
                        textFormat: Text.PlainText
                        color: Kirigami.Theme.negativeTextColor
                        wrapMode: Text.Wrap
                    }
                }
                IconButton {
                    icon.name: "view-refresh"
                    text: i18nc("@action:button", "Restart Plugin")
                    onClicked: App.plugins.restart(item.modelData.uuid)
                }
                IconButton {
                    icon.name: "text-x-log"
                    text: i18nc("@action:button", "Show Log")
                    onClicked: App.plugins.showLog(item.modelData.uuid)
                }
                IconButton {
                    icon.name: "edit-delete"
                    text: i18nc("@action:button", "Uninstall Plugin")
                    onClicked: {
                        removePrompt.uuid = item.modelData.uuid;
                        removePrompt.name = item.modelData.name;
                        removePrompt.open();
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            icon.name: "plugins"
            text: i18n("No plugins installed")
            explanation: i18n("Download a file ending in .streamDeckPlugin and install it here, or drop it onto the window.")
        }
    }

    Dialogs.FileDialog {
        id: fileDialog

        title: i18nc("@title:window", "Install Plugin")
        nameFilters: [i18n("Stream Deck plugins (%1)", "*.streamDeckPlugin")]
        onAccepted: App.plugins.open(selectedFile)
    }

    Kirigami.PromptDialog {
        id: removePrompt

        property string uuid
        property string name

        title: i18nc("@title:window", "Uninstall %1", name)
        subtitle: i18n("Settings and sign-ins of the plugin are deleted. Its keys stay on the deck and work again if you reinstall it.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Uninstall")
            icon.name: "edit-delete"
            onTriggered: {
                App.plugins.remove(removePrompt.uuid);
                removePrompt.close();
            }
        }
    }
}
