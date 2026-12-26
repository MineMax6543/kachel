// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.ComboBox {
        Layout.minimumWidth: Kirigami.Units.gridUnit * 12
        Kirigami.FormData.label: i18nc("@label:listbox", "Profile:")
        model: App.profiles
        textRole: "name"
        valueRole: "id"
        currentIndex: App.profiles.findIndex(profile => profile.id === root.settings.profile)
        displayText: currentIndex < 0 ? i18n("Choose a profile") : currentText
        onActivated: root.set("profile", currentValue)
    }

    QQC2.SpinBox {
        objectName: "pageBox"
        Kirigami.FormData.label: i18nc("@label:spinbox", "Page:")
        from: 0
        to: 99
        value: root.settings.page ?? 0
        textFromValue: value => value === 0 ? i18nc("whichever page the profile opens by itself", "Any") : value.toString()
        valueFromText: text => parseInt(text) || 0
        onValueModified: root.set("page", value)
    }
}
