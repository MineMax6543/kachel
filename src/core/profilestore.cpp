// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/profilestore.h"

#include <QCollator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSaveFile>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcStore, "kachel.store", QtInfoMsg)

namespace
{
bool writeJson(const QString &path, const QJsonObject &json)
{
    QSaveFile file(path);
    const QByteArray data = QJsonDocument(json).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        qCWarning(lcStore) << "Cannot save" << path << file.errorString();
        return false;
    }
    return true;
}
}

ProfileStore::ProfileStore(const QString &directory)
    : m_root(directory)
{
}

QDir ProfileStore::deviceDir(const QString &device) const
{
    // Serial numbers are plain letters and digits; don't let anything else become a path.
    QString name = device;
    name.removeIf([](QChar c) {
        return !c.isLetterOrNumber() && c != u'-' && c != u'_';
    });
    const QDir dir(m_root.filePath(u"decks/"_s + name));
    dir.mkpath(u"."_s);
    return dir;
}

QList<Profile> ProfileStore::loadAll(const QString &device) const
{
    QList<Profile> profiles;
    const QDir dir = deviceDir(device);
    const QStringList names = dir.entryList({u"*.profile.json"_s}, QDir::Files);
    for (const QString &name : names) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly)) {
            qCWarning(lcStore) << "Cannot read" << file.fileName() << file.errorString();
            continue;
        }
        if (const auto profile = Profile::fromJson(QJsonDocument::fromJson(file.readAll()).object())) {
            profiles.append(*profile);
        } else {
            const QString aside = file.fileName() + u".broken-"_s + QString::number(QDateTime::currentSecsSinceEpoch());
            qCWarning(lcStore) << "Unreadable profile kept as" << aside;
            file.close();
            file.rename(aside);
        }
    }
    QCollator collator;
    collator.setNumericMode(true);
    std::ranges::sort(profiles, [&collator](const Profile &a, const Profile &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return profiles;
}

bool ProfileStore::save(const QString &device, const Profile &profile)
{
    return writeJson(deviceDir(device).filePath(profile.id + u".profile.json"_s), profile.toJson());
}

void ProfileStore::remove(const QString &device, const QString &profile)
{
    deviceDir(device).remove(profile + u".profile.json"_s);
}

DeckSettings ProfileStore::loadSettings(const QString &device) const
{
    DeckSettings settings;
    QFile file(deviceDir(device).filePath(u"deck.json"_s));
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
        settings.brightness = std::clamp(json["brightness"_L1].toInt(settings.brightness), 0, 100);
        settings.profile = json["profile"_L1].toString();
    }
    return settings;
}

bool ProfileStore::saveSettings(const QString &device, const DeckSettings &settings)
{
    return writeJson(deviceDir(device).filePath(u"deck.json"_s), {{u"brightness"_s, settings.brightness}, {u"profile"_s, settings.profile}});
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
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex().left(32));
    const QDir dir(m_root.filePath(u"images"_s));
    dir.mkpath(u"."_s);
    const QString target = dir.filePath(hash + u'.' + suffix.toLower());
    if (QFile::exists(target)) {
        return target;
    }
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        return {};
    }
    return target;
}
