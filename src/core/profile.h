// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actiondefinition.h"

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include <optional>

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

    static TitleStyle fromDefinition(const StateDefinition &state);
    static TitleStyle fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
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

    static ActionInstance create(const ActionDefinition &definition);
    static std::optional<ActionInstance> fromJson(const QJsonObject &json);
    QJsonObject toJson() const;
    const KeyAppearance &currentAppearance() const;
};

struct Page {
    QString id;
    QString parent; ///< the page a folder was created on; empty for normal pages
    QMap<int, ActionInstance> keys;

    static Page create(const QString &parent = {});
    bool isFolder() const
    {
        return !parent.isEmpty();
    }
};

/** A named set of pages and folders. Always has at least one normal page. */
struct Profile {
    QString id;
    QString name;
    QList<Page> pages;
    QStringList apps; ///< IDs of the apps that bring this profile up

    static Profile create(const QString &name);
    static std::optional<Profile> fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

    Page *page(const QString &id);
    const Page *page(const QString &id) const;
    /** The normal pages in display order. */
    QStringList pageOrder() const;
    /** Removes a page and every folder below it. */
    void removePage(const QString &id);
};

/** A new random ID, safe to use as a file name. */
QString createId();
