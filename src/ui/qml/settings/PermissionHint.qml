// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** Explains what has to be allowed before key presses arrive in other apps. */
QQC2.Label {
    Layout.fillWidth: true
    text: {
        switch (Qt.platform.os) {
        case "osx":
            return i18n("macOS must allow Kachel to press keys: System Settings → Privacy & Security → Accessibility.");
        case "windows":
            return i18n("Does not work in apps that run as administrator.");
        default:
            return i18n("The first time you use this, Plasma asks whether Kachel may control the keyboard.");
        }
    }
    font: Kirigami.Theme.smallFont
    color: Kirigami.Theme.disabledTextColor
    wrapMode: Text.Wrap
}
