// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kachel.ui

/** Marks an action that opens an app on the deck itself, instead of doing something on the computer. */
QQC2.Label {
    id: root

    /** Off where something else already explains the action. */
    property bool explained: true
    /** Tells which decks are too small, instead of what the action is. */
    property bool aboutSize: false

    readonly property bool lit: !aboutSize && App.fitsDeckApps
    readonly property color accent: lit ? Kirigami.Theme.highlightColor : aboutSize && !App.fitsDeckApps ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.disabledTextColor
    readonly property string explanation: i18n("Runs on the deck itself: it fills all keys. A column at the edge has those to go back and to scroll.") + "\n" + i18n("Works on Stream Deck, XL and + XL. Mini, Neo, + and Pedal have too few keys.")

    objectName: aboutSize ? "deckSizeTag" : "deckAppTag"
    text: aboutSize ? i18nc("@label:tag names of Stream Deck models that an action does not support", "Not for Mini, Neo, + and Pedal") : i18nc("@label:tag for an action that runs on the Stream Deck itself, keep it short", "Deck App")
    font: Kirigami.Theme.smallFont
    color: accent
    elide: Text.ElideRight
    leftPadding: Kirigami.Units.smallSpacing + 2
    rightPadding: leftPadding
    topPadding: 1
    bottomPadding: 1

    background: Rectangle {
        radius: height / 2
        color: Qt.alpha(root.accent, 0.15)
        border.width: 1
        border.color: Qt.alpha(root.accent, 0.5)
    }

    HoverHandler {
        id: hover

        enabled: root.explained
    }
    QQC2.ToolTip.text: explanation
    QQC2.ToolTip.visible: hover.hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
}
