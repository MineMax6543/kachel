// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"

#include <QMutex>
#include <QString>
#include <QStringList>

#include <map>
#include <optional>

/** The icon packs to choose pictures for keys from. Only reading icons is safe in other threads. */
class IconLibrary
{
public:
    struct Pack {
        QString id;
        QString name;
        QString author;
        QString version;
        int icons = 0;
        bool own = false; ///< added by the user, and not a part of the app
    };
    enum class Error { None, Unreadable, Encrypted };

    /** Packs are added to @p folder. Those in @p bundled come with the app. */
    void setFolders(const QString &folder, const QStringList &bundled);

    /** By name, those of the app last. Reads them when it is called for the first time. */
    QList<Pack> packs();
    std::optional<Pack> pack(const QString &id);
    /** Adds a *.streamDeckIconPack file or a newer version of one that is here. @p id gets its ID. */
    Error install(const QString &file, QString *id, QString *detail);
    bool remove(const QString &id);

    /** Numbers of the icons that match all words. Empty text matches every icon. */
    QList<int> search(const QString &pack, const QString &text);
    QString iconName(const QString &pack, int icon);
    /** The picture file, or nothing. */
    QByteArray data(const QString &pack, int icon);

private:
    struct Entry {
        Pack about;
        rust::Box<core::IconPack> pack;
    };
    void load();

    QMutex m_mutex;
    QString m_folder;
    QStringList m_bundled;
    bool m_loaded = false;
    std::map<QString, Entry> m_packs;
};
