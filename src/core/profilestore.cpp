// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/profilestore.h"

#include "core/convert.h"

#include <QCollator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

ProfileStore::ProfileStore(const QString &directory)
    : m_directory(directory)
{
}

const QString &ProfileStore::directory() const
{
    return m_directory;
}

QList<Profile> ProfileStore::loadAll(const QString &device) const
{
    QList<Profile> profiles = Convert::profiles(core::store_load_all(*core::new_store(Bridge::text(m_directory)), Bridge::text(device)));
    QCollator collator;
    collator.setNumericMode(true);
    std::ranges::sort(profiles, [&collator](const Profile &a, const Profile &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return profiles;
}

QString ProfileStore::importImage(const QString &path)
{
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly)) {
        return {};
    }
    return importImage(source.readAll(), QFileInfo(path).suffix());
}

QString ProfileStore::importImage(const QByteArray &data, const QString &suffix)
{
    return Bridge::text(core::new_store(Bridge::text(m_directory))->import_image(Bridge::bytes(data), Bridge::text(suffix)));
}
