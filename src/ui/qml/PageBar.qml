// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** The pages of the profile, or the way out of a folder. */
RowLayout {
    id: root

    spacing: Kirigami.Units.largeSpacing

    function removePage(): void {
        App.pageHasKeys() ? pagePrompt.open() : App.removePage();
    }

    component Pill: Rectangle {
        default property alias content: row.data

        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, 0.08)

        Row {
            id: row
        }
    }

    Pill {
        visible: App.viewName.length > 0

        PillButton {
            objectName: "closeView"
            text: i18nc("@action:button, name of an action", "Close %1", App.viewName)
            onClicked: App.closeView()
        }
    }

    Pill {
        visible: App.inFolder && App.viewName.length === 0

        PillButton {
            text: i18nc("@action:button", "Leave Folder")
            onClicked: App.leaveFolder()
        }
    }

    Pill {
        visible: !App.inFolder && App.viewName.length === 0

        Repeater {
            model: App.inFolder ? [] : App.pages

            PillButton {
                id: page

                required property string modelData
                required property int index

                objectName: "page" + index
                text: index + 1
                active: modelData === App.pageId
                tip: i18n("Page %1", index + 1)
                onClicked: App.goToPage(modelData)

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: {
                        App.goToPage(page.modelData);
                        pageMenu.popup();
                    }
                }
            }
        }

        PillButton {
            objectName: "addPage"
            icon.name: "tabler-plus"
            tip: i18nc("@action:button", "Add Page")
            onClicked: App.addPage()
        }
    }

    Pill {
        visible: !App.inFolder && App.pages.length > 1 && App.viewName.length === 0

        PillButton {
            objectName: "removePage"
            icon.name: "tabler-trash"
            tip: i18nc("@action:button", "Delete Page")
            onClicked: root.removePage()
        }
    }

    QQC2.Menu {
        id: pageMenu

        QQC2.MenuItem {
            text: i18nc("@action:inmenu", "Delete Page")
            icon.name: "tabler-trash"
            enabled: App.pages.length > 1
            onTriggered: root.removePage()
        }
    }

    Kirigami.PromptDialog {
        id: pagePrompt

        title: i18nc("@title:window", "Delete Page")
        subtitle: i18n("This page and all its keys will be deleted.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Delete Page")
            icon.name: "tabler-trash"
            onTriggered: {
                App.removePage();
                pagePrompt.close();
            }
        }
    }
}
