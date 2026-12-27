// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/desktopcolors.h"

#include "kde/plasma.h"

#include <KColorSchemeManager>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QModelIndex>
#include <QStyleHints>

using namespace Qt::StringLiterals;

namespace
{
const QString Portal = u"org.freedesktop.portal.Desktop"_s;
const QString Path = u"/org/freedesktop/portal/desktop"_s;
const QString Settings = u"org.freedesktop.portal.Settings"_s;
const QString Group = u"org.freedesktop.appearance"_s;
const QString Key = u"color-scheme"_s;

void forgetColors()
{
    // KColorSchemeManager takes the colors it has set itself for ones of the desktop, and then
    // never changes them again.
    qApp->setProperty("KDE_COLOR_SCHEME_PATH", {});
}
}

DesktopColors::DesktopColors(QObject *parent)
    : QObject(parent)
{
    if (Plasma::isRunning()) {
        KColorSchemeManager::instance();
        return;
    }
    // Before the manager is there, to be asked first.
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &forgetColors);
    KColorSchemeManager::instance()->setAutosaveChanges(false);

    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(Portal, Path, Settings, u"SettingChanged"_s, this, SLOT(settingChanged(QString, QString, QDBusVariant)));
    QDBusMessage read = QDBusMessage::createMethodCall(Portal, Path, Settings, u"Read"_s);
    read << Group << Key;
    auto *call = new QDBusPendingCallWatcher(bus.asyncCall(read), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        if (const QDBusPendingReply<QDBusVariant> reply = *call; !reply.isError()) {
            apply(reply.value().variant());
        }
    });
}

void DesktopColors::settingChanged(const QString &group, const QString &key, const QDBusVariant &value)
{
    if (group == Group && key == Key) {
        apply(value.variant());
    }
}

void DesktopColors::apply(const QVariant &value)
{
    // The answer to Read is wrapped twice.
    const QVariant inner = value.canConvert<QDBusVariant>() ? value.value<QDBusVariant>().variant() : value;
    constexpr uint Dark = 1; // 2 is light, and with 0 it is up to Qt, which may know the theme
    KColorSchemeManager *manager = KColorSchemeManager::instance();
    forgetColors();
    manager->activateScheme(manager->indexForSchemeId(inner.toUInt() == Dark ? u"BreezeDark"_s : QString()));
}
