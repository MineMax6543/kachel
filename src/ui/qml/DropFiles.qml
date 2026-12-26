// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kachel.ui

/** Takes plugins and profiles that are dropped anywhere on the window. */
DropArea {
    anchors.fill: parent
    z: -1
    onEntered: drag => drag.accepted = drag.hasUrls && /\.(streamDeck(Plugin|Profile|ProfilesBackup)|kachelProfile)$/i.test(drag.urls[0])
    onDropped: drop => {
        if (/Plugin$/i.test(drop.urls[0])) {
            App.plugins.open(drop.urls[0]);
        } else {
            App.importProfiles(drop.urls[0]);
        }
    }
}
