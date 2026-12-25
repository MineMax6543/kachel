// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** Explains the question that Plasma asks before the first key press. */
QQC2.Label {
    Layout.fillWidth: true
    text: i18n("The first time you use this, Plasma asks whether Kachel may control the keyboard.")
    font: Kirigami.Theme.smallFont
    color: Kirigami.Theme.disabledTextColor
    wrapMode: Text.Wrap
}
