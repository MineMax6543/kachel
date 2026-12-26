// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

SettingsForm {
    id: root

    QQC2.SpinBox {
        objectName: "delayBox"
        Kirigami.FormData.label: i18nc("@label:spinbox length of a pause", "Wait:")
        from: 0
        to: 60 * 60 * 1000
        stepSize: 100
        editable: true
        value: root.settings.duration ?? 1000
        textFromValue: value => i18nc("milliseconds", "%1 ms", value)
        valueFromText: text => parseInt(text.replace(/[^0-9]/g, "")) || 0
        onValueModified: root.set("duration", value)
    }
}
