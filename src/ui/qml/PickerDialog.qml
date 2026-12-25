// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** Lets the user choose from a long list. The model has the roles itemId, name, iconName and maybe group. */
Kirigami.Dialog {
    id: root

    property alias model: list.model
    readonly property alias searchText: search.text
    /** Starts the names of the objects inside, for tests. */
    required property string kind
    property bool grouped: false
    property string emptyText

    signal picked(string itemId, string name)

    function choose(item: Item): void {
        root.close();
        root.picked(item.itemId, item.name);
    }

    preferredWidth: Kirigami.Units.gridUnit * 22
    preferredHeight: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Cancel
    // Not after the animation, which would lose what is typed meanwhile.
    onAboutToShow: {
        search.text = "";
        search.forceActiveFocus();
    }
    onOpened: search.forceActiveFocus()

    header: Kirigami.SearchField {
        id: search

        objectName: root.kind + "Search"
        autoAccept: false // or a pause in typing would choose the first match
        Keys.onDownPressed: list.forceActiveFocus()
        onAccepted: {
            if (list.count > 0) {
                root.choose(list.itemAtIndex(Math.max(list.currentIndex, 0)));
            }
        }
    }

    ListView {
        id: list

        objectName: root.kind + "List"
        clip: true
        section.property: root.grouped ? "group" : ""
        section.delegate: Kirigami.ListSectionHeader {
            required property string section

            width: ListView.view.width
            text: section
        }

        delegate: QQC2.ItemDelegate {
            required property string itemId
            required property string name
            required property string iconName

            objectName: root.kind + ":" + itemId
            width: ListView.view.width
            text: name
            icon.name: iconName
            highlighted: ListView.isCurrentItem && ListView.view.activeFocus
            Keys.onReturnPressed: root.choose(this)
            onClicked: root.choose(this)
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 2
            visible: list.count === 0
            text: root.emptyText
        }
    }
}
