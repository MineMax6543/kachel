// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kachel.ui

SettingsForm {
    id: root

    QQC2.CheckBox {
        Kirigami.FormData.label: i18nc("@label", "Show:")
        text: i18nc("@option:check", "Name of the track")
        checked: root.settings.showTitle ?? true
        onToggled: root.set("showTitle", checked)
    }
}
