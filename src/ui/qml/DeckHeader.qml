// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Name of the deck with its profile, and the way to the settings. */
RowLayout {
    id: root

    spacing: Kirigami.Units.smallSpacing

    ColumnLayout {
        spacing: 0

        HeaderButton {
            // The text lines up with the keys, not the frame around it.
            Layout.leftMargin: -leftPadding
            text: App.deckNames[App.deckIndex] ?? ""
            font.bold: true
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
            menu: App.deckNames.length > 1 ? deckMenu : null
        }

        HeaderButton {
            objectName: "profileBox"
            Layout.leftMargin: -leftPadding
            text: App.profileName
            menu: profileMenu
            Accessible.name: i18n("Profile: %1", App.profileName)
        }
    }

    Item {
        Layout.fillWidth: true
    }

    IconButton {
        objectName: "pluginsButton"
        icon.name: "tabler-puzzle"
        text: i18nc("@action:button", "Manage Plugins")
        onClicked: App.showSettings("plugins")
    }

    IconButton {
        objectName: "menuButton"
        icon.name: "tabler-settings"
        text: i18nc("@action:button", "Settings")
        onClicked: App.showSettings()
    }

    QQC2.Menu {
        id: deckMenu

        Instantiator {
            model: App.deckNames
            delegate: QQC2.MenuItem {
                required property string modelData
                required property int index

                text: modelData
                icon.name: index === App.deckIndex ? "tabler-check" : ""
                onTriggered: App.deckIndex = index
            }
            onObjectAdded: (index, object) => deckMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => deckMenu.removeItem(object)
        }
    }

    QQC2.Menu {
        id: profileMenu

        Instantiator {
            model: App.profiles
            delegate: QQC2.MenuItem {
                required property var modelData

                objectName: "profile:" + modelData.name
                text: modelData.name
                icon.name: modelData.id === App.profileId ? "tabler-check" : ""
                onTriggered: App.switchProfile(modelData.id)
            }
            onObjectAdded: (index, object) => profileMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => profileMenu.removeItem(object)
        }

        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "New Profile…")
            icon.name: "tabler-plus"
            onTriggered: nameDialog.ask(false)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Import Profile…")
            icon.name: "tabler-file-import"
            onTriggered: importDialog.open()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Rename Profile…")
            icon.name: "tabler-pencil"
            onTriggered: nameDialog.ask(true)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Link to Apps…")
            icon.name: "tabler-app-window"
            onTriggered: appsDialog.open()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Delete Profile…")
            icon.name: "tabler-trash"
            enabled: App.profiles.length > 1
            onTriggered: deletePrompt.open()
        }
    }

    Dialogs.FileDialog {
        id: importDialog

        title: i18nc("@title:window", "Import Profile")
        nameFilters: [i18n("Stream Deck profiles (%1)", "*.streamDeckProfile *.streamDeckProfilesBackup")]
        onAccepted: App.importProfiles(selectedFile)
    }

    ProfileAppsDialog {
        id: appsDialog

        objectName: "profileAppsDialog"
    }

    Kirigami.PromptDialog {
        id: nameDialog

        property bool rename: false

        function ask(rename: bool): void {
            nameDialog.rename = rename;
            nameField.text = rename ? App.profileName : "";
            open();
            nameField.forceActiveFocus();
            nameField.selectAll();
        }

        title: rename ? i18nc("@title:window", "Rename Profile") : i18nc("@title:window", "New Profile")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: {
            if (rename) {
                App.renameProfile(nameField.text);
            } else {
                App.createProfile(nameField.text);
            }
        }

        QQC2.TextField {
            id: nameField

            placeholderText: i18nc("@info:placeholder", "Name")
            onTextChanged: nameDialog.standardButton(Kirigami.Dialog.Ok).enabled = text.trim().length > 0
            onAccepted: {
                if (text.trim().length > 0) {
                    nameDialog.accept();
                }
            }
        }
    }

    Kirigami.PromptDialog {
        id: deletePrompt

        title: i18nc("@title:window", "Delete Profile")
        subtitle: i18n("“%1” and all its keys will be deleted. This cannot be undone.", App.profileName)
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Delete Profile")
            icon.name: "tabler-trash"
            onTriggered: {
                App.removeProfile();
                deletePrompt.close();
            }
        }
    }
}
