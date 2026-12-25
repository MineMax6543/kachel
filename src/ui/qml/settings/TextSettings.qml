// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.ScrollView {
        Kirigami.FormData.label: i18nc("@label:textbox", "Text:")
        Layout.fillWidth: true
        Layout.preferredHeight: Kirigami.Units.gridUnit * 4

        QQC2.TextArea {
            objectName: "textField"
            text: root.settings.text ?? ""
            wrapMode: Text.Wrap
            onTextChanged: {
                if (text !== (root.settings.text ?? "")) {
                    root.set("text", text);
                }
            }
        }
    }

    QQC2.CheckBox {
        text: i18nc("@option:check", "Press Enter afterwards")
        checked: root.settings.enter ?? false
        onToggled: root.set("enter", checked)
    }

    PermissionHint {}
}
