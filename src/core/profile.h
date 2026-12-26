// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

struct TitleStyle {
    enum class Alignment { Top, Middle, Bottom };

    bool visible = true;
    Alignment alignment = Alignment::Bottom;
    QColor color = Qt::white;
    QString family; ///< empty means the system font
    int size = 12; ///< relative to a key of 72 units
    bool bold = false;
    bool italic = false;
    bool underline = false;

    bool operator==(const TitleStyle &) const = default;
};

/** What the user chose for one state of a key. Empty values fall back to the action's own. */
struct KeyAppearance {
    QString title;
    QString image; ///< an ImageLoader reference
    TitleStyle style;

    bool operator==(const KeyAppearance &) const = default;
};

/** An action placed on a key. */
struct ActionInstance {
    QString context; ///< identifies this instance towards plugins; unique and never reused
    QString action; ///< ActionDefinition::uuid
    QJsonObject settings;
    QJsonObject resources;
    int state = 0;
    QList<KeyAppearance> appearance; ///< one entry per state, never empty
    QList<ActionInstance> steps; ///< the actions this one is made of; they have none themselves
    int lane = 0; ///< of a step: the list it is in
};

struct Page {
    QString id;
    QString parent; ///< the page a folder was created on; empty for normal pages
    QMap<int, ActionInstance> keys;

    bool isFolder() const
    {
        return !parent.isEmpty();
    }
};

/** How a profile behaves while the deck shows it. */
struct ProfileOptions {
    bool carousel = true; ///< turning pages goes on at the other end
    bool resume = false; ///< comes back with the page that was shown last instead of the first one
    bool pageKeys = true; ///< new pages come with keys to turn the page
    bool lastPageKey = false; ///< the last page has a key for the next page, too, which leads to the first in a carousel
    int brightness = -1; ///< percent, or below 0 for the brightness of the deck

    bool operator==(const ProfileOptions &) const = default;
};

/** A named set of pages and folders. Always has at least one normal page. */
struct Profile {
    QString id;
    QString name;
    QList<Page> pages;
    QStringList apps; ///< IDs of the apps that bring this profile up
    ProfileOptions options;
    QString background; ///< file with a picture behind all keys, or empty

    const Page *page(const QString &id) const;
    /** The normal pages in display order. */
    QStringList pageOrder() const;
};

/** A new random ID, safe to use as a file name. */
QString createId();
