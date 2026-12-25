// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/profile.h"

#include <QJsonArray>
#include <QUuid>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr int FormatVersion = 1;

QString alignmentName(TitleStyle::Alignment alignment)
{
    switch (alignment) {
    case TitleStyle::Alignment::Top:
        return u"top"_s;
    case TitleStyle::Alignment::Middle:
        return u"middle"_s;
    case TitleStyle::Alignment::Bottom:
        break;
    }
    return u"bottom"_s;
}

TitleStyle::Alignment alignmentFromName(const QString &name)
{
    if (name == "top"_L1) {
        return TitleStyle::Alignment::Top;
    }
    return name == "middle"_L1 ? TitleStyle::Alignment::Middle : TitleStyle::Alignment::Bottom;
}
}

QString createId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

TitleStyle TitleStyle::fromDefinition(const StateDefinition &state)
{
    TitleStyle style;
    style.visible = state.showTitle;
    style.alignment = alignmentFromName(state.titleAlignment);
    if (const QColor color = QColor::fromString(state.titleColor); color.isValid()) {
        style.color = color;
    }
    style.family = state.fontFamily;
    if (state.fontSize > 0) {
        style.size = std::clamp(state.fontSize, 6, 36);
    }
    style.bold = state.fontStyle.contains("Bold"_L1, Qt::CaseInsensitive);
    style.italic = state.fontStyle.contains("Italic"_L1, Qt::CaseInsensitive);
    style.underline = state.fontUnderline;
    return style;
}

TitleStyle TitleStyle::fromJson(const QJsonObject &json)
{
    TitleStyle style;
    style.visible = json["visible"_L1].toBool(true);
    style.alignment = alignmentFromName(json["alignment"_L1].toString());
    if (const QColor color = QColor::fromString(json["color"_L1].toString()); color.isValid()) {
        style.color = color;
    }
    style.family = json["family"_L1].toString();
    style.size = std::clamp(json["size"_L1].toInt(12), 6, 36);
    style.bold = json["bold"_L1].toBool();
    style.italic = json["italic"_L1].toBool();
    style.underline = json["underline"_L1].toBool();
    return style;
}

QJsonObject TitleStyle::toJson() const
{
    return {
        {u"visible"_s, visible},
        {u"alignment"_s, alignmentName(alignment)},
        {u"color"_s, color.name()},
        {u"family"_s, family},
        {u"size"_s, size},
        {u"bold"_s, bold},
        {u"italic"_s, italic},
        {u"underline"_s, underline},
    };
}

ActionInstance ActionInstance::create(const ActionDefinition &definition)
{
    ActionInstance instance;
    instance.context = createId();
    instance.action = definition.uuid;
    for (const StateDefinition &state : definition.states) {
        instance.appearance.append({{}, {}, TitleStyle::fromDefinition(state)});
    }
    if (instance.appearance.isEmpty()) {
        instance.appearance.append(KeyAppearance());
    }
    return instance;
}

std::optional<ActionInstance> ActionInstance::fromJson(const QJsonObject &json)
{
    ActionInstance instance;
    instance.context = json["context"_L1].toString();
    instance.action = json["action"_L1].toString();
    if (instance.context.isEmpty() || instance.action.isEmpty()) {
        return std::nullopt;
    }
    instance.settings = json["settings"_L1].toObject();
    instance.resources = json["resources"_L1].toObject();
    const QJsonArray states = json["states"_L1].toArray();
    for (const QJsonValue &value : states) {
        const QJsonObject state = value.toObject();
        instance.appearance.append({state["title"_L1].toString(), state["image"_L1].toString(), TitleStyle::fromJson(state["style"_L1].toObject())});
    }
    if (instance.appearance.isEmpty()) {
        instance.appearance.append(KeyAppearance());
    }
    instance.state = std::clamp(json["state"_L1].toInt(), 0, int(instance.appearance.size()) - 1);
    return instance;
}

QJsonObject ActionInstance::toJson() const
{
    QJsonArray states;
    for (const KeyAppearance &state : appearance) {
        states.append(QJsonObject{{u"title"_s, state.title}, {u"image"_s, state.image}, {u"style"_s, state.style.toJson()}});
    }
    QJsonObject json{{u"context"_s, context}, {u"action"_s, action}, {u"settings"_s, settings}, {u"state"_s, state}, {u"states"_s, states}};
    if (!resources.isEmpty()) {
        json.insert(u"resources"_s, resources);
    }
    return json;
}

const KeyAppearance &ActionInstance::currentAppearance() const
{
    return appearance.at(std::clamp<qsizetype>(state, 0, appearance.size() - 1));
}

Page Page::create(const QString &parent)
{
    return {createId(), parent, {}};
}

Profile Profile::create(const QString &name)
{
    return {createId(), name, {Page::create()}, {}};
}

std::optional<Profile> Profile::fromJson(const QJsonObject &json)
{
    Profile profile;
    profile.id = json["id"_L1].toString();
    profile.name = json["name"_L1].toString();
    profile.apps = json["apps"_L1].toVariant().toStringList();
    if (profile.id.isEmpty() || json["version"_L1].toInt() != FormatVersion) {
        return std::nullopt;
    }
    const QJsonArray pages = json["pages"_L1].toArray();
    for (const QJsonValue &value : pages) {
        const QJsonObject object = value.toObject();
        Page page{object["id"_L1].toString(), object["parent"_L1].toString(), {}};
        if (page.id.isEmpty()) {
            continue;
        }
        const QJsonObject keys = object["keys"_L1].toObject();
        for (auto it = keys.begin(); it != keys.end(); ++it) {
            bool ok = false;
            const int key = it.key().toInt(&ok);
            if (auto instance = ActionInstance::fromJson(it.value().toObject()); ok && instance) {
                page.keys.insert(key, *instance);
            }
        }
        profile.pages.append(page);
    }
    if (profile.pageOrder().isEmpty()) {
        profile.pages.prepend(Page::create());
    }
    return profile;
}

QJsonObject Profile::toJson() const
{
    QJsonArray pageArray;
    for (const Page &page : pages) {
        QJsonObject keys;
        for (auto it = page.keys.begin(); it != page.keys.end(); ++it) {
            keys.insert(QString::number(it.key()), it->toJson());
        }
        pageArray.append(QJsonObject{{u"id"_s, page.id}, {u"parent"_s, page.parent}, {u"keys"_s, keys}});
    }
    return {{u"version"_s, FormatVersion}, {u"id"_s, id}, {u"name"_s, name}, {u"pages"_s, pageArray}, {u"apps"_s, QJsonArray::fromStringList(apps)}};
}

Page *Profile::page(const QString &id)
{
    const auto it = std::ranges::find(pages, id, &Page::id);
    return it == pages.end() ? nullptr : &*it;
}

const Page *Profile::page(const QString &id) const
{
    const auto it = std::ranges::find(pages, id, &Page::id);
    return it == pages.end() ? nullptr : &*it;
}

QStringList Profile::pageOrder() const
{
    QStringList order;
    for (const Page &page : pages) {
        if (!page.isFolder()) {
            order.append(page.id);
        }
    }
    return order;
}

void Profile::removePage(const QString &id)
{
    QStringList pending{id};
    while (!pending.isEmpty()) {
        const QString current = pending.takeFirst();
        for (const Page &page : std::as_const(pages)) {
            if (page.parent == current) {
                pending.append(page.id);
            }
        }
        pages.removeIf([&current](const Page &page) {
            return page.id == current;
        });
    }
    if (pageOrder().isEmpty()) {
        pages.prepend(Page::create());
    }
}
