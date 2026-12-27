// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

/**
 * Things the Plasma desktop can be asked for over D-Bus. The lists wait for the answer. Virtual
 * desktops work in others, too, see desktoplink.h.
 */
namespace Plasma
{
struct Item {
    QString id;
    QString name;
};

/** Whether this is a Plasma session, or an unknown one. */
bool isRunning();

/** Apps and parts of the desktop that have global shortcuts. */
QList<Item> shortcutGroups();
QList<Item> shortcuts(const QString &group);
/** Does what the shortcut does, whether or not a key is assigned to it. */
void invokeShortcut(const QString &group, const QString &shortcut);

QList<Item> virtualDesktops();
void switchDesktop(const QString &id);
void nextDesktop();
void previousDesktop();

QList<Item> activities();
void switchActivity(const QString &id);
void nextActivity();
void previousActivity();
}
