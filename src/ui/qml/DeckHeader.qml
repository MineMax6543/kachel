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
        objectName: "undoButton"
        icon.name: "tabler-arrow-back-up"
        text: i18nc("@action:button", "Undo")
        enabled: App.canUndo
        onClicked: App.undo()
    }

    IconButton {
        objectName: "redoButton"
        icon.name: "tabler-arrow-forward-up"
        text: i18nc("@action:button", "Redo")
        enabled: App.canRedo
        onClicked: App.redo()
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
            onTriggered: dialogs.create()
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Import Profiles…")
            icon.name: "tabler-file-import"
            onTriggered: dialogs.importFile()
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Rename…")
            icon.name: "tabler-pencil"
            onTriggered: dialogs.rename(App.profileId, App.profileName)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Duplicate")
            icon.name: "tabler-copy"
            onTriggered: App.switchProfile(App.duplicateProfile(App.profileId))
        }
        QQC2.MenuItem {
            objectName: "profileOptions"
            text: i18nc("@action:inmenu", "Options…")
            icon.name: "tabler-adjustments"
            onTriggered: dialogs.showOptions(App.profileId)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Link to Apps…")
            icon.name: "tabler-app-window"
            onTriggered: dialogs.linkApps(App.profileId)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Export…")
            icon.name: "tabler-file-export"
            onTriggered: dialogs.exportFile(App.profileId)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Export for Elgato's App…")
            icon.name: "tabler-file-export"
            onTriggered: dialogs.exportFile(App.profileId, true)
        }
        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Delete")
            icon.name: "tabler-trash"
            enabled: App.profiles.length > 1
            onTriggered: dialogs.remove(App.profileId, App.profileName)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            objectName: "manageProfiles"
            text: i18nc("@action:inmenu", "Manage Profiles…")
            icon.name: "tabler-list-details"
            onTriggered: App.showSettings("profiles")
        }
    }

    ProfileDialogs {
        id: dialogs
    }
}
