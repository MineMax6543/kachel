// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    readonly property string group: settings.group ?? ""
    readonly property var groups: Desktop.shortcutGroups()
    readonly property var shortcuts: Desktop.shortcuts(group)

    QQC2.ComboBox {
        Kirigami.FormData.label: i18nc("@label:listbox", "App:")
        objectName: "shortcutGroup"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 14
        model: root.groups
        textRole: "name"
        valueRole: "id"
        currentIndex: root.groups.findIndex(group => group.id === root.group)
        displayText: currentIndex < 0 ? i18n("Choose an app") : currentText
        onActivated: root.edited({
            "group": currentValue
        })
    }

    QQC2.ComboBox {
        Kirigami.FormData.label: i18nc("@label:listbox", "Shortcut:")
        objectName: "shortcutName"
        Layout.minimumWidth: Kirigami.Units.gridUnit * 14
        enabled: root.group.length > 0
        model: root.shortcuts
        textRole: "name"
        valueRole: "id"
        currentIndex: root.shortcuts.findIndex(shortcut => shortcut.id === root.settings.shortcut)
        displayText: currentIndex < 0 ? i18n("Choose a shortcut") : currentText
        onActivated: root.edited({
            "group": root.group,
            "shortcut": currentValue,
            "name": currentText
        })
    }
}
