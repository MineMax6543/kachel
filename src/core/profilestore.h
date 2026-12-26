// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

/** Where profiles and the pictures of their keys are kept. The core reads and writes the files. */
class ProfileStore
{
public:
    explicit ProfileStore(const QString &directory);

    /** Sorted by name. */
    QList<Profile> loadAll(const QString &device) const;

    /** Copies a picture chosen by the user, so the key survives if the original is moved. */
    QString importImage(const QString &path);
    /** The same for the content of a file whose name ends in @p suffix. */
    QString importImage(const QByteArray &data, const QString &suffix);
    const QString &directory() const;

private:
    const QString m_directory;
};
