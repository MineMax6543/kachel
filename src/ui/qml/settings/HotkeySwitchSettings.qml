// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kquickcontrols as KQuickControls
import org.kachel.ui

SettingsForm {
    id: root

    component Recorder: KQuickControls.KeySequenceItem {
        required property string name

        objectName: name + "Recorder"
        patterns: KQuickControls.ShortcutPattern.Key | KQuickControls.ShortcutPattern.Modifier | KQuickControls.ShortcutPattern.ModifierAndKey
        multiKeyShortcutsAllowed: false
        // The point is to press shortcuts that are in use.
        checkForConflictsAgainst: KQuickControls.ShortcutType.None
        keySequence: Desktop.keysFromText(root.settings[name] ?? "")
        onKeySequenceModified: root.set(name, Desktop.textFromKeys(keySequence))
    }

    Recorder {
        Kirigami.FormData.label: i18nc("@label:chooser", "First press:")
        name: "keys"
    }
    Recorder {
        Kirigami.FormData.label: i18nc("@label:chooser", "Second press:")
        name: "keys2"
    }

    PermissionHint {}
}
