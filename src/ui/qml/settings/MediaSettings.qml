// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    ChoiceBox {
        Kirigami.FormData.label: i18nc("@label:listbox", "When pressed:")
        objectName: "mediaCommand"
        model: [
            {
                "value": "playpause",
                "text": i18n("Play or pause")
            },
            {
                "value": "next",
                "text": i18n("Next track")
            },
            {
                "value": "previous",
                "text": i18n("Previous track")
            },
            {
                "value": "stop",
                "text": i18n("Stop")
            }
        ]
        value: root.settings.command ?? "playpause"
        onChosen: value => root.set("command", value)
    }
}
