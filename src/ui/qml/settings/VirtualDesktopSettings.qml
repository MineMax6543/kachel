// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kachel.ui

TargetForm {
    nextText: i18n("Next desktop")
    previousText: i18n("Previous desktop")
    targets: Desktop.virtualDesktops()
}
