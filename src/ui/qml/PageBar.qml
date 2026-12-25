// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

RowLayout {
    id: root

    spacing: Kirigami.Units.smallSpacing

    Item {
        Layout.fillWidth: true
    }

    QQC2.Button {
        visible: App.inFolder
        text: i18nc("@action:button", "Leave Folder")
        icon.name: "go-up"
        onClicked: App.leaveFolder()
    }

    Repeater {
        model: App.inFolder ? [] : App.pages

        QQC2.ToolButton {
            required property string modelData
            required property int index

            text: index + 1
            checkable: true
            autoExclusive: true
            checked: modelData === App.pageId
            Accessible.name: i18n("Page %1", index + 1)
            onClicked: App.goToPage(modelData)
        }
    }

    IconButton {
        objectName: "addPage"
        visible: !App.inFolder
        icon.name: "list-add"
        text: i18nc("@action:button", "Add Page")
        onClicked: App.addPage()
    }

    IconButton {
        visible: !App.inFolder && App.pages.length > 1
        icon.name: "edit-delete"
        text: i18nc("@action:button", "Delete Page")
        onClicked: App.pageHasKeys() ? pagePrompt.open() : App.removePage()
    }

    Item {
        Layout.fillWidth: true
    }

    Kirigami.PromptDialog {
        id: pagePrompt

        title: i18nc("@title:window", "Delete Page")
        subtitle: i18n("This page and all its keys will be deleted. This cannot be undone.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Delete Page")
            icon.name: "edit-delete"
            onTriggered: {
                App.removePage();
                pagePrompt.close();
            }
        }
    }
}
