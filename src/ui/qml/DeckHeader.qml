// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

QQC2.ToolBar {
    id: root

    RowLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        QQC2.ComboBox {
            visible: App.deckNames.length > 1
            model: App.deckNames
            currentIndex: App.deckIndex
            Accessible.name: i18n("Deck")
            onActivated: index => App.deckIndex = index
        }

        QQC2.Label {
            text: i18nc("@label:listbox", "Profile:")
        }

        QQC2.ComboBox {
            id: profileBox

            objectName: "profileBox"
            Layout.preferredWidth: Kirigami.Units.gridUnit * 12
            model: App.profiles
            textRole: "name"
            valueRole: "id"
            currentIndex: App.profiles.findIndex(profile => profile.id === App.profileId)
            Accessible.name: i18n("Profile")
            onActivated: App.switchProfile(currentValue)
        }

        QQC2.ToolButton {
            id: menuButton

            icon.name: "overflow-menu"
            objectName: "menuButton"
            text: i18nc("@action:button", "Profiles and Settings")
            display: QQC2.AbstractButton.IconOnly
            down: menu.visible
            Accessible.role: Accessible.ButtonMenu
            onClicked: menu.popup(menuButton, 0, menuButton.height)

            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered && !menu.visible
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

            QQC2.Menu {
                id: menu

                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "New Profile…")
                    icon.name: "list-add"
                    onTriggered: nameDialog.ask(false)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Import Profile…")
                    icon.name: "document-import"
                    onTriggered: importDialog.open()
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Rename Profile…")
                    icon.name: "edit-rename"
                    onTriggered: nameDialog.ask(true)
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Link to Apps…")
                    icon.name: "preferences-system-windows"
                    onTriggered: appsDialog.open()
                }
                QQC2.MenuItem {
                    text: i18nc("@action:inmenu", "Delete Profile…")
                    icon.name: "edit-delete"
                    enabled: App.profiles.length > 1
                    onTriggered: deletePrompt.open()
                }
                QQC2.MenuSeparator {}
                QQC2.MenuItem {
                    objectName: "autostartItem"
                    text: i18nc("@option:check", "Start at Login")
                    checkable: true
                    checked: App.autostart
                    onTriggered: App.autostart = checked
                }
            }
        }

        Item {
            Layout.fillWidth: true
        }

        Kirigami.Icon {
            source: "brightness-high-symbolic"
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
        }

        QQC2.Slider {
            objectName: "brightnessSlider"
            Layout.preferredWidth: Kirigami.Units.gridUnit * 9
            from: 5
            to: 100
            value: App.brightness
            Accessible.name: i18n("Brightness")
            onMoved: App.brightness = value

            QQC2.ToolTip.text: i18nc("@info:tooltip", "Brightness: %1%", App.brightness)
            QQC2.ToolTip.visible: hovered || pressed
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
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
            icon.name: "edit-delete"
            onTriggered: {
                App.removeProfile();
                deletePrompt.close();
            }
        }
    }
}
