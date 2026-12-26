// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kachel.ui

/** Takes plugins, profiles and icon packs that are dropped anywhere on the window. */
DropArea {
    anchors.fill: parent
    z: -1
    onEntered: drag => drag.accepted = drag.hasUrls && /\.(streamDeck(Plugin|Profile|ProfilesBackup|IconPack)|kachel(Plugin|Profile))$/i.test(drag.urls[0])
    onDropped: drop => {
        if (/Plugin$/i.test(drop.urls[0])) {
            App.plugins.open(drop.urls[0]);
        } else if (/IconPack$/i.test(drop.urls[0])) {
            App.addIconPack(drop.urls[0]);
        } else {
            App.importProfiles(drop.urls[0]);
        }
    }
}
