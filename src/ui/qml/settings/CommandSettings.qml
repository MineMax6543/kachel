// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.TextField {
        Kirigami.FormData.label: i18nc("@label:textbox", "Command:")
        objectName: "commandField"
        Layout.fillWidth: true
        font: Kirigami.Theme.fixedWidthFont ?? Kirigami.Theme.defaultFont // it is new
        placeholderText: "notify-send Hello"
        text: root.settings.command ?? ""
        onTextEdited: root.set("command", text)
    }

    QQC2.Label {
        Layout.fillWidth: true
        text: i18n("Runs in the background from your home folder, without a terminal window.")
        font: Kirigami.Theme.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
}
