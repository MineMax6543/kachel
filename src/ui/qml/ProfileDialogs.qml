// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** What the menu and the settings page can do with profiles, as far as it needs a dialog. */
Item {
    id: root

    function create(): void {
        nameDialog.ask("", "");
    }
    function rename(id: string, name: string): void {
        nameDialog.ask(id, name);
    }
    function linkApps(id: string): void {
        appsDialog.openFor(id);
    }
    function showOptions(id: string): void {
        optionsDialog.openFor(id);
    }
    function importFile(): void {
        importDialog.open();
    }
    /** All profiles for an empty ID. Only a single one can be written for Elgato's app. */
    function exportFile(id: string, forElgato = false): void {
        exportDialog.profileId = id;
        exportDialog.forElgato = forElgato;
        const folder = StandardPaths.writableLocation(StandardPaths.DocumentsLocation);
        exportDialog.currentFolder = folder;
        exportDialog.selectedFile = folder + "/" + encodeURIComponent(App.exportName(id, forElgato));
        exportDialog.open();
    }
    function remove(id: string, name: string): void {
        const shown = id === App.profileId;
        const undo = () => {
            const restored = App.restoreProfile(id);
            if (shown) {
                App.switchProfile(restored);
            }
        };
        if (App.removeProfile(id)) {
            applicationWindow().showPassiveNotification(i18n("“%1” was deleted", name), "long", i18nc("@action:button", "Undo"), undo);
        }
    }

    ProfileAppsDialog {
        id: appsDialog

        objectName: "profileAppsDialog"
    }

    ProfileOptionsDialog {
        id: optionsDialog
    }

    Dialogs.FileDialog {
        id: importDialog

        title: i18nc("@title:window", "Import Profiles")
        nameFilters: [i18n("Profiles (%1)", "*.kachelProfile *.streamDeckProfile *.streamDeckProfilesBackup")]
        onAccepted: App.importProfiles(selectedFile)
    }

    Dialogs.FileDialog {
        id: exportDialog

        property string profileId
        property bool forElgato: false

        title: forElgato ? i18nc("@title:window", "Export for Elgato's App") : profileId.length > 0 ? i18nc("@title:window", "Export Profile") : i18nc("@title:window", "Back Up All Profiles")
        fileMode: Dialogs.FileDialog.SaveFile
        defaultSuffix: forElgato ? "streamDeckProfile" : "kachelProfile"
        nameFilters: [forElgato ? i18n("Stream Deck profiles (%1)", "*.streamDeckProfile") : i18n("Kachel profiles (%1)", "*.kachelProfile")]
        onAccepted: {
            if (forElgato) {
                App.exportForElgato(profileId, selectedFile); // tells what is missing by itself
            } else if (App.exportProfiles(profileId, selectedFile)) {
                applicationWindow().showPassiveNotification(profileId.length > 0 ? i18n("Profile exported") : i18n("All profiles backed up"));
            }
        }
    }

    Kirigami.PromptDialog {
        id: nameDialog

        /** Empty for a new profile. */
        property string profileId

        function ask(id: string, name: string): void {
            profileId = id;
            nameField.text = name;
            open();
            nameField.forceActiveFocus();
            nameField.selectAll();
        }

        title: profileId.length > 0 ? i18nc("@title:window", "Rename Profile") : i18nc("@title:window", "New Profile")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: {
            if (profileId.length > 0) {
                App.renameProfile(profileId, nameField.text);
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
}
