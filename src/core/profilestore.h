// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

#include <QDir>

/** Settings of one physical deck. */
struct DeckSettings {
    int brightness = 70;
    QString profile; ///< ID of the active profile
};

/**
 * Reads and writes profiles as JSON files, one per profile. Files are replaced atomically.
 * An unreadable file is set aside, never overwritten.
 */
class ProfileStore
{
public:
    explicit ProfileStore(const QString &directory);

    /** Sorted by name. */
    QList<Profile> loadAll(const QString &device) const;
    bool save(const QString &device, const Profile &profile);
    void remove(const QString &device, const QString &profile);

    DeckSettings loadSettings(const QString &device) const;
    bool saveSettings(const QString &device, const DeckSettings &settings);

    /** Copies a picture chosen by the user, so the key survives if the original is moved. */
    QString importImage(const QString &path);
    /** The same for a picture that is not a file. @p suffix is the usual end of its file name. */
    QString importImage(const QByteArray &data, const QString &suffix);

private:
    QDir deviceDir(const QString &device) const;

    QDir m_root;
};
