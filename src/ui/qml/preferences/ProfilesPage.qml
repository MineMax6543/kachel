// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kachel.ui

/** All profiles of the deck, and what to do with them. */
PreferencePage {
    id: root

    function describe(profile: var): string {
        const pages = i18np("1 page", "%1 pages", profile.pages);
        const parts = profile.isDefault ? [i18nc("profile that the deck starts with", "Default"), pages] : [pages];
        const apps = profile.apps.map(app => app.name).join(", ");
        if (apps.length > 0) {
            parts.push(i18nc("names of apps that a profile belongs to", "shown for %1", apps));
        }
        return parts.join(" · ");
    }

    needsDeck: true

    FormCard.FormHeader {
        title: i18nc("@title:group", "Profiles of This Deck")
    }
    FormCard.FormCard {
        Repeater {
            id: list

            model: App.profiles

            delegate: ColumnLayout {
                id: item

                required property var modelData
                required property int index
                readonly property bool shown: modelData.id === App.profileId

                objectName: "profileRow:" + modelData.name
                spacing: 0

                FormCard.FormDelegateSeparator {
                    visible: item.index > 0
                }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    background: null
                    focusPolicy: Qt.NoFocus

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Icon {
                            Layout.rightMargin: Kirigami.Units.largeSpacing
                            source: "tabler-check"
                            opacity: item.shown ? 1 : 0
                            implicitWidth: Kirigami.Units.iconSizes.smallMedium
                            implicitHeight: implicitWidth
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0

                            QQC2.Label {
                                Layout.fillWidth: true
                                text: item.modelData.name
                                textFormat: Text.PlainText
                                font.bold: item.shown
                                elide: Text.ElideRight
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: root.describe(item.modelData)
                                textFormat: Text.PlainText
                                color: Kirigami.Theme.disabledTextColor
                                elide: Text.ElideRight
                            }
                        }
                        IconButton {
                            objectName: "moveUp:" + item.modelData.name
                            icon.name: "tabler-arrow-up"
                            text: i18nc("@action:button", "Move Up")
                            enabled: item.index > 0
                            onClicked: App.moveProfile(item.modelData.id, -1)
                        }
                        IconButton {
                            objectName: "moveDown:" + item.modelData.name
                            icon.name: "tabler-arrow-down"
                            text: i18nc("@action:button", "Move Down")
                            enabled: item.index < list.count - 1
                            onClicked: App.moveProfile(item.modelData.id, 1)
                        }
                        IconButton {
                            id: more

                            objectName: "more:" + item.modelData.name
                            icon.name: "tabler-dots-vertical"
                            text: i18nc("@action:button", "More")
                            onClicked: {
                                // The list is made anew with every change, but the menu stays.
                                menu.profile = item.modelData;
                                menu.popup(more, 0, more.height);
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
            text: i18nc("@action:button", "New Profile…")
            icon.name: "tabler-plus"
            onClicked: dialogs.create()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Import Profiles or Backup…")
            description: i18n("Adds to your profiles and never replaces one.")
            icon.name: "tabler-file-import"
            onClicked: dialogs.importFile()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Back Up All Profiles…")
            description: i18n("The file includes the settings of your keys, which may contain passwords.")
            icon.name: "tabler-file-export"
            onClicked: dialogs.exportFile("")
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Recently Deleted")
        visible: deleted.count > 0
    }
    FormCard.FormCard {
        visible: deleted.count > 0

        Repeater {
            id: deleted

            model: App.deletedProfiles

            delegate: FormCard.AbstractFormDelegate {
                id: lost

                required property var modelData

                Layout.fillWidth: true
                background: null
                focusPolicy: Qt.NoFocus

                contentItem: RowLayout {
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        QQC2.Label {
                            Layout.fillWidth: true
                            text: lost.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            text: lost.modelData.time
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    QQC2.Button {
                        objectName: "restore:" + lost.modelData.name
                        text: i18nc("@action:button", "Restore")
                        icon.name: "tabler-restore"
                        onClicked: App.restoreProfile(lost.modelData.id)
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: i18nc("@action:button", "Delete Permanently…")
            icon.name: "tabler-trash"
            onClicked: forgetPrompt.open()
        }
    }
    FormCard.FormSectionText {
        visible: deleted.count > 0
        text: i18n("Kachel keeps the last 20 deleted profiles.")
    }

    QQC2.Menu {
        id: menu

        property var profile: ({})

        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Show on Deck")
            icon.name: "tabler-layout-grid"
            enabled: menu.profile.id !== App.profileId
            onTriggered: App.switchProfile(menu.profile.id)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Rename…")
            icon.name: "tabler-pencil"
            onTriggered: dialogs.rename(menu.profile.id, menu.profile.name)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Duplicate")
            icon.name: "tabler-copy"
            onTriggered: App.duplicateProfile(menu.profile.id)
        }
        QQC2.MenuItem {
            objectName: "defaultProfile"
            text: menu.profile.isDefault ? i18nc("@action:inmenu", "No Longer Use as Default") : i18nc("@action:inmenu", "Use as Default")
            icon.name: "tabler-star"
            onTriggered: App.setDefaultProfile(menu.profile.isDefault ? "" : menu.profile.id)
        }
        QQC2.MenuItem {
            objectName: "optionsOfProfile"
            text: i18nc("@action:inmenu", "Options…")
            icon.name: "tabler-adjustments"
            onTriggered: dialogs.showOptions(menu.profile.id)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Link to Apps…")
            icon.name: "tabler-app-window"
            onTriggered: dialogs.linkApps(menu.profile.id)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Export…")
            icon.name: "tabler-file-export"
            onTriggered: dialogs.exportFile(menu.profile.id)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Export for Elgato's App…")
            icon.name: "tabler-file-export"
            onTriggered: dialogs.exportFile(menu.profile.id, true)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            objectName: "deleteProfile"
            text: i18nc("@action:inmenu", "Delete")
            icon.name: "tabler-trash"
            enabled: App.profiles.length > 1
            onTriggered: dialogs.remove(menu.profile.id, menu.profile.name)
        }
    }

    ProfileDialogs {
        id: dialogs
    }

    Kirigami.PromptDialog {
        id: forgetPrompt

        title: i18nc("@title:window", "Delete Permanently")
        subtitle: i18np("One deleted profile cannot be restored any more after this.", "%1 deleted profiles cannot be restored any more after this.", deleted.count)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Delete Permanently")
            icon.name: "tabler-trash"
            onTriggered: {
                App.forgetDeletedProfiles();
                forgetPrompt.close();
            }
        }
    }
}
