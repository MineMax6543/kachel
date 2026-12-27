// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/plasma.h"

#include "kde/desktoplink.h"

#include <QCollator>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
constexpr int Timeout = 1000;

struct Address {
    QString service;
    QString path;
    QString interface;
};
const Address Shortcuts{u"org.kde.kglobalaccel"_s, u"/kglobalaccel"_s, u"org.kde.KGlobalAccel"_s};
const Address KWin{u"org.kde.KWin"_s, u"/KWin"_s, u"org.kde.KWin"_s};
const Address Desktops{u"org.kde.KWin"_s, u"/VirtualDesktopManager"_s, u"org.kde.KWin.VirtualDesktopManager"_s};
const Address Activities{u"org.kde.ActivityManager"_s, u"/ActivityManager/Activities"_s, u"org.kde.ActivityManager.Activities"_s};

QDBusMessage message(const Address &address, const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage call = QDBusMessage::createMethodCall(address.service, address.path, address.interface, method);
    call.setArguments(arguments);
    return call;
}

QVariant ask(const Address &address, const QString &method, const QVariantList &arguments = {})
{
    return QDBusConnection::sessionBus().call(message(address, method, arguments), QDBus::Block, Timeout).arguments().value(0);
}

void tell(const Address &address, const QString &method, const QVariantList &arguments = {})
{
    QDBusConnection::sessionBus().asyncCall(message(address, method, arguments));
}

QList<Plasma::Item> sorted(QList<Plasma::Item> items)
{
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    collator.setNumericMode(true);
    std::ranges::sort(items, [&collator](const Plasma::Item &a, const Plasma::Item &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return items;
}

// Every entry is a list of: group, shortcut, name of the group, name of the shortcut.
QList<QStringList> shortcutEntries(const QVariant &answer)
{
    return qdbus_cast<QList<QStringList>>(answer);
}
}

bool Plasma::isRunning()
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return desktop.isEmpty() || desktop.split(u':').contains("KDE"_L1, Qt::CaseInsensitive);
}

QList<Plasma::Item> Plasma::shortcutGroups()
{
    QList<Item> groups;
    const auto entries = shortcutEntries(ask(Shortcuts, u"allMainComponents"_s));
    for (const QStringList &entry : entries) {
        const QString id = entry.value(0);
        // The second place holds the name here, unlike in the entries of single shortcuts.
        const QString name = entry.value(2).isEmpty() ? entry.value(1) : entry.value(2);
        if (!id.isEmpty()) {
            groups.append({id, name.isEmpty() ? id : name});
        }
    }
    return sorted(groups);
}

QList<Plasma::Item> Plasma::shortcuts(const QString &group)
{
    if (group.isEmpty()) {
        return {};
    }
    QList<Item> shortcuts;
    const auto entries = shortcutEntries(ask(Shortcuts, u"allActionsForComponent"_s, {QStringList{group, {}, {}, {}}}));
    for (const QStringList &entry : entries) {
        shortcuts.append({entry.value(1), entry.value(3).isEmpty() ? entry.value(1) : entry.value(3)});
    }
    return sorted(shortcuts);
}

void Plasma::invokeShortcut(const QString &group, const QString &shortcut)
{
    const auto path = ask(Shortcuts, u"getComponent"_s, {group}).value<QDBusObjectPath>();
    if (!path.path().isEmpty()) {
        tell({Shortcuts.service, path.path(), u"org.kde.kglobalaccel.Component"_s}, u"invokeShortcut"_s, {shortcut});
    }
}

QList<Plasma::Item> Plasma::virtualDesktops()
{
    if (const DesktopLink *link = DesktopLink::instance()) {
        QList<Item> items;
        const auto workspaces = link->workspaces();
        for (const DesktopLink::Workspace &workspace : workspaces) {
            items.append({workspace.id, workspace.name});
        }
        return items;
    }
    const Address properties{Desktops.service, Desktops.path, u"org.freedesktop.DBus.Properties"_s};
    const QVariant answer = ask(properties, u"Get"_s, {Desktops.interface, u"desktops"_s}).value<QDBusVariant>().variant();
    if (!answer.canConvert<QDBusArgument>()) {
        return {};
    }
    QList<Item> desktops;
    const auto argument = answer.value<QDBusArgument>();
    argument.beginArray();
    while (!argument.atEnd()) {
        uint position = 0;
        Item desktop;
        argument.beginStructure();
        argument >> position >> desktop.id >> desktop.name;
        argument.endStructure();
        desktops.append(desktop);
    }
    argument.endArray();
    return desktops;
}

void Plasma::switchDesktop(const QString &id)
{
    if (DesktopLink *link = DesktopLink::instance()) {
        link->switchTo(id);
        return;
    }
    const Address properties{Desktops.service, Desktops.path, u"org.freedesktop.DBus.Properties"_s};
    tell(properties, u"Set"_s, {Desktops.interface, u"current"_s, QVariant::fromValue(QDBusVariant(id))});
}

void Plasma::nextDesktop()
{
    DesktopLink *link = DesktopLink::instance();
    link ? link->step(1) : tell(KWin, u"nextDesktop"_s);
}

void Plasma::previousDesktop()
{
    DesktopLink *link = DesktopLink::instance();
    link ? link->step(-1) : tell(KWin, u"previousDesktop"_s);
}

QList<Plasma::Item> Plasma::activities()
{
    QList<Item> activities;
    const QStringList ids = ask(Activities, u"ListActivities"_s).toStringList();
    for (const QString &id : ids) {
        activities.append({id, ask(Activities, u"ActivityName"_s, {id}).toString()});
    }
    return sorted(activities);
}

void Plasma::switchActivity(const QString &id)
{
    tell(Activities, u"SetCurrentActivity"_s, {id});
}

void Plasma::nextActivity()
{
    tell(Activities, u"NextActivity"_s);
}

void Plasma::previousActivity()
{
    tell(Activities, u"PreviousActivity"_s);
}
