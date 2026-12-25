// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** A list to choose one value from. The model holds objects with value and text. */
QQC2.ComboBox {
    id: root

    property var value
    /** Shown if the value is not in the list. */
    property string missingText

    signal chosen(var value)

    Layout.minimumWidth: Kirigami.Units.gridUnit * 12
    textRole: "text"
    valueRole: "value"
    currentIndex: model.findIndex(choice => choice.value === value)
    displayText: currentIndex < 0 ? missingText : currentText
    onActivated: root.chosen(currentValue)
}
