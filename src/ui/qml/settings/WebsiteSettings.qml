// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.TextField {
        Kirigami.FormData.label: i18nc("@label:textbox", "Address:")
        objectName: "urlField"
        Layout.fillWidth: true
        placeholderText: "https://kde.org"
        inputMethodHints: Qt.ImhUrlCharactersOnly
        text: root.settings.url ?? ""
        onTextEdited: root.set("url", text)
    }
}
