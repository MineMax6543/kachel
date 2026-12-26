// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

/** The installed plugins, and what to do with them. */
PreferencePage {
    FormCard.FormHeader {
        title: i18nc("@title:group", "Installed Plugins")
    }
    FormCard.FormCard {
        objectName: "pluginList"

        FormCard.FormPlaceholderMessageDelegate {
            visible: App.plugins.installed.length === 0
            icon.name: "tabler-puzzle"
            text: i18n("No plugins installed")
            explanation: i18n("Download a file ending in .kachelPlugin or .streamDeckPlugin and install it here, or drop it onto the window.")
        }

        Repeater {
            model: App.plugins.installed

            delegate: ColumnLayout {
                id: item

                required property var modelData
                required property int index

                objectName: "plugin:" + modelData.uuid
                spacing: 0

                FormCard.FormDelegateSeparator {
                    visible: item.index > 0
                }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    background: null
                    focusPolicy: Qt.NoFocus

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
                            icon.name: "tabler-refresh"
                            text: i18nc("@action:button", "Restart Plugin")
                            onClicked: App.plugins.restart(item.modelData.uuid)
                        }
                        IconButton {
                            icon.name: "tabler-file-text"
                            text: i18nc("@action:button", "Show Log")
                            onClicked: App.plugins.showLog(item.modelData.uuid)
                        }
                        IconButton {
                            icon.name: "tabler-trash"
                            text: i18nc("@action:button", "Uninstall Plugin")
                            onClicked: {
                                removePrompt.uuid = item.modelData.uuid;
                                removePrompt.name = item.modelData.name;
                                removePrompt.open();
                            }
                        }
                    }
                }
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing * 2

        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Install from File…")
            icon.name: "tabler-plus"
            onClicked: fileDialog.open()
        }
    }
    FormCard.FormSectionText {
        text: i18n("Plugins that Elgato encrypts for its own app cannot be installed.")
    }

    Dialogs.FileDialog {
        id: fileDialog

        title: i18nc("@title:window", "Install Plugin")
        nameFilters: [i18n("Plugins (%1)", "*.kachelPlugin *.streamDeckPlugin")]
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
            icon.name: "tabler-trash"
            onTriggered: {
                App.plugins.remove(removePrompt.uuid);
                removePrompt.close();
            }
        }
    }
}
