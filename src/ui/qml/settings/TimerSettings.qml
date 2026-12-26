// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

SettingsForm {
    id: root

    readonly property int seconds: settings.seconds ?? 300

    function change(hours: int, minutes: int, seconds: int): void {
        set("seconds", Math.max(1, hours * 3600 + minutes * 60 + seconds));
    }

    RowLayout {
        Kirigami.FormData.label: i18nc("@label length of a countdown", "Time:")
        spacing: Kirigami.Units.smallSpacing

        QQC2.SpinBox {
            id: hours

            objectName: "timerHours"
            to: 23
            editable: true
            value: Math.floor(root.seconds / 3600)
            textFromValue: value => i18nc("hours, short", "%1 h", value)
            valueFromText: text => parseInt(text) || 0
            onValueModified: root.change(value, minutes.value, seconds.value)
        }
        QQC2.SpinBox {
            id: minutes

            objectName: "timerMinutes"
            to: 59
            editable: true
            value: Math.floor(root.seconds / 60) % 60
            textFromValue: value => i18nc("minutes, short", "%1 min", value)
            valueFromText: text => parseInt(text) || 0
            onValueModified: root.change(hours.value, value, seconds.value)
        }
        QQC2.SpinBox {
            id: seconds

            objectName: "timerSeconds"
            to: 59
            editable: true
            value: root.seconds % 60
            textFromValue: value => i18nc("seconds, short", "%1 s", value)
            valueFromText: text => parseInt(text) || 0
            onValueModified: root.change(hours.value, minutes.value, value)
        }
    }

    QQC2.Label {
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 20
        text: i18n("Press the key to start or pause. Hold it to start over.")
        wrapMode: Text.Wrap
        opacity: 0.7
    }
}
