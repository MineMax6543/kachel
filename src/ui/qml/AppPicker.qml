// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Lets the user choose an installed app. */
PickerDialog {
    id: root

    title: i18nc("@title:window", "Choose App")
    kind: "app"
    emptyText: i18n("No matching apps")
    model: AppModel {
        filterText: root.searchText
        extraApps: App.otherApps
    }
}
