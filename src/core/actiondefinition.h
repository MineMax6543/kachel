// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

/** Look of one state of an action, as given by its plugin. Images are plugin-specific references. */
struct StateDefinition {
    QString image;
    QString name;
    QString title;
    bool showTitle = true;
    QString titleAlignment; ///< top, middle or bottom
    QString titleColor;
    QString fontFamily;
    int fontSize = 0; ///< 0 means default
    QString fontStyle;
    bool fontUnderline = false;
};

/** Something the user can put on a key or dial. */
struct ActionDefinition {
    QString uuid;
    QString name;
    QString icon;
    QString tooltip;
    QString propertyInspector; ///< path relative to the plugin, may be empty
    QList<StateDefinition> states;
    bool supportsKeys = true;
    bool supportsDials = false;
    QString dialLayout; ///< of the strip above the dial: a name such as $B1, or a file of the plugin
    QString dialIcon; ///< in place of the picture for keys
    QString dialBackground;
    QStringList dialHints; ///< what turning, pressing, touching and holding does; may be shorter
    bool userTitleEnabled = true;
    bool automaticStates = true;
    bool visible = true;
    bool inMultiActions = true; ///< can be a step of a multi-action
    bool inKeyLogic = true; ///< the same for actions that depend on how the key or dial is used
    bool opensView = false; ///< a deck app, which fills the deck when it is pressed; not on small decks
    /** Hears about a press at once, as it matters how long the key is held. Otherwise, keyDown() and
     *  keyUp() both come when the key is released. Dials always act at once. */
    bool actsOnPress = false;
};
