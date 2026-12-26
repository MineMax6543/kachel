// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

#include <QMap>

class DeckDevice;
class ActionRegistry;
class ProfileStore;

/** The profiles in a *.streamDeckProfile file, translated to our own actions, or in a *.kachelProfile file. */
class ElgatoProfile
{
public:
    enum class Error { None, Unreadable, Unsafe, Newer };

    QList<Profile> profiles;
    int keys = 0; ///< number of keys taken over
    int outside = 0; ///< keys left out because the deck is too small
    int foreignPaths = 0; ///< keys that open something by its path on Windows or macOS
    /** Names of actions that nothing here provides, with the number of keys. */
    QMap<QString, int> unsupported; ///< built into Elgato's app
    QMap<QString, int> plugins; ///< from plugins that are not installed
    Error error = Error::Unreadable;
    QString detail; ///< technical detail for the log

    /**
     * Reads @p file for a deck like @p deck. Pictures are put into @p store. Keys without a
     * counterpart keep their look and settings, but do nothing.
     */
    static ElgatoProfile read(const QString &file, const DeckDevice &deck, const ActionRegistry &registry, ProfileStore &store);

    /** The action and settings that do the same as one built into Elgato's app. */
    struct Translation {
        QString action;
        QJsonObject settings;
    };
    static std::optional<Translation> translate(const QString &uuid, const QJsonObject &settings);
    /** The name of the folder that holds the page with this ID in format version 2. */
    static QString folderName(const QString &pageId);
};
