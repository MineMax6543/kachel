// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kachel.ui

TargetForm {
    nextText: i18n("Next activity")
    previousText: i18n("Previous activity")
    targets: Desktop.activities()
}
