// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

/** Base of the settings of built-in actions. */
Kirigami.FormLayout {
    id: root

    /** The current settings of the key. */
    property var settings: ({})

    /** Emitted with the complete new settings. */
    signal edited(var settings)

    function set(name: string, value: var): void {
        const copy = Object.assign({}, settings);
        copy[name] = value;
        edited(copy);
    }
}
