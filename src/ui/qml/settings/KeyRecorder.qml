// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kquickcontrols as KQuickControls

/** Records any key or key combination, also single keys such as F13 and keys such as Ctrl alone. */
KQuickControls.KeySequenceItem {
    id: root

    multiKeyShortcutsAllowed: false
    // The point is to press shortcuts that are in use.
    checkForConflictsAgainst: KQuickControls.ShortcutType.None

    Component.onCompleted: {
        if ("patterns" in root) {
            const pattern = KQuickControls.ShortcutPattern;
            root["patterns"] = pattern.Key | pattern.Modifier | pattern.ModifierAndKey;
        } else { // before KDE Frameworks 6.16
            root["modifierlessAllowed"] = true;
            root["modifierOnlyAllowed"] = true;
        }
    }
}
