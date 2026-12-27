// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

/** A slider for a form. Kirigami Addons has one only since version 1.15. */
FormCard.AbstractFormDelegate {
    id: root

    required property string label
    property string valueText: ""
    property alias value: slider.value
    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize

    /** The user has changed the value. */
    signal moved()

    focusPolicy: Qt.NoFocus
    background: null

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: root.label
                elide: Text.ElideRight
                Accessible.ignored: true
            }
            QQC2.Label {
                text: root.valueText
                Accessible.ignored: true
            }
        }
        QQC2.Slider {
            id: slider

            objectName: "formSlider"
            Layout.fillWidth: true
            Accessible.name: root.label
            onMoved: root.moved()
        }
    }
}
