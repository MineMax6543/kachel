// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

SettingsForm {
    id: root

    QQC2.SpinBox {
        objectName: "pageBox"
        Kirigami.FormData.label: i18nc("@label:spinbox", "Page:")
        from: 1
        to: 99
        value: root.settings.page ?? 1
        onValueModified: root.set("page", value)
    }
}
