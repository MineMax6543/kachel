// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    function choose(url: url): void {
        root.set("path", decodeURIComponent(url.toString().replace(/^file:\/\//, "")));
    }

    RowLayout {
        Kirigami.FormData.label: i18nc("@label:textbox", "File or folder:")
        Layout.fillWidth: true

        QQC2.TextField {
            objectName: "pathField"
            Layout.fillWidth: true
            placeholderText: "~/Documents"
            text: root.settings.path ?? ""
            onTextEdited: root.set("path", text)
        }
        IconButton {
            icon.name: "tabler-file"
            text: i18nc("@action:button", "Choose File…")
            onClicked: fileDialog.open()
        }
        IconButton {
            icon.name: "tabler-folder-open"
            text: i18nc("@action:button", "Choose Folder…")
            onClicked: folderDialog.open()
        }
    }

    Dialogs.FileDialog {
        id: fileDialog

        onAccepted: root.choose(selectedFile)
    }

    Dialogs.FolderDialog {
        id: folderDialog

        onAccepted: root.choose(selectedFolder)
    }
}
