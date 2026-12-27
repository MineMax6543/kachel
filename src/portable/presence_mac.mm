// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/presence.h"

#include <QCoreApplication>

#import <AppKit/AppKit.h>

std::optional<QString> Presence::appInFront()
{
    @autoreleasepool {
        NSRunningApplication *app = [[NSWorkspace sharedWorkspace] frontmostApplication];
        if (!app || app.processIdentifier == QCoreApplication::applicationPid()) {
            return {};
        }
        return QString::fromNSString(app.bundleIdentifier ? app.bundleIdentifier : app.localizedName);
    }
}

qint64 Presence::idleMilliseconds()
{
    return qint64(CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateHIDSystemState, kCGAnyInputEventType) * 1000);
}

bool Presence::isLocked()
{
    @autoreleasepool {
        NSDictionary *session = CFBridgingRelease(CGSessionCopyCurrentDictionary());
        return [session[@"CGSSessionScreenIsLocked"] boolValue];
    }
}
