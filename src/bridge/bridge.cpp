// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge/bridge.h"

#include <QJsonDocument>

rust::Vec<rust::String> Bridge::list(const QStringList &texts)
{
    rust::Vec<rust::String> list;
    list.reserve(size_t(texts.size()));
    for (const QString &each : texts) {
        list.push_back(text(each));
    }
    return list;
}

QStringList Bridge::list(const rust::Vec<rust::String> &texts)
{
    QStringList list;
    for (const rust::String &each : texts) {
        list.append(text(each));
    }
    return list;
}

rust::String Bridge::json(const QJsonObject &json)
{
    const QByteArray data = QJsonDocument(json).toJson(QJsonDocument::Compact);
    return rust::String::lossy(data.constData(), size_t(data.size()));
}

QJsonObject Bridge::json(const rust::String &json)
{
    return QJsonDocument::fromJson(QByteArray::fromRawData(json.data(), qsizetype(json.size()))).object();
}
