// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls
import org.kachel.ui

SettingsForm {
    id: root

    KQuickControls.KeySequenceItem {
        id: recorder

        Kirigami.FormData.label: i18nc("@label:chooser", "Keys:")
        objectName: "hotkeyRecorder"
        patterns: KQuickControls.ShortcutPattern.Key | KQuickControls.ShortcutPattern.Modifier | KQuickControls.ShortcutPattern.ModifierAndKey
        multiKeyShortcutsAllowed: false
        // The point is to press shortcuts that are in use.
        checkForConflictsAgainst: KQuickControls.ShortcutType.None
        keySequence: Desktop.keysFromText(root.settings.keys ?? "")
        onKeySequenceModified: root.set("keys", Desktop.textFromKeys(keySequence))
    }

    PermissionHint {}
}
