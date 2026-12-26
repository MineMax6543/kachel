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

/** Something the user can put on a key. */
struct ActionDefinition {
    QString uuid;
    QString name;
    QString icon;
    QString tooltip;
    QString propertyInspector; ///< path relative to the plugin, may be empty
    QList<StateDefinition> states;
    bool supportsKeys = true;
    bool userTitleEnabled = true;
    bool automaticStates = true;
    bool visible = true;
    bool inMultiActions = true; ///< can be a step of a multi-action
    bool opensView = false; ///< shows more keys when it is pressed
};
