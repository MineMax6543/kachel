// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    KeyRecorder {
        id: recorder

        Kirigami.FormData.label: i18nc("@label:chooser", "Keys:")
        objectName: "hotkeyRecorder"
        keySequence: Desktop.keysFromText(root.settings.keys ?? "")
        onKeySequenceModified: root.set("keys", Desktop.textFromKeys(keySequence))
    }

    PermissionHint {}
}
