// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/mediaplayers.h"

#import <AppKit/AppKit.h>
#include <IOKit/hidsystem/IOLLEvent.h>
#include <IOKit/hidsystem/ev_keymap.h>

using namespace Qt::StringLiterals;

/** The media keys are no keys but messages, and need the same permission as pressing keys. */
bool MediaPlayers::send(const QString &command)
{
    if (command == "Stop"_L1 || !AXIsProcessTrusted()) {
        return false; // there is no such key
    }
    const int key = command == "Next"_L1 ? NX_KEYTYPE_NEXT : command == "Previous"_L1 ? NX_KEYTYPE_PREVIOUS : NX_KEYTYPE_PLAY;
    @autoreleasepool {
        for (const int state : {NX_KEYDOWN, NX_KEYUP}) {
            NSEvent *event = [NSEvent otherEventWithType:NSEventTypeSystemDefined
                                                location:NSZeroPoint
                                           modifierFlags:NSEventModifierFlags(state << 8)
                                               timestamp:0
                                            windowNumber:0
                                                 context:nil
                                                 subtype:NX_SUBTYPE_AUX_CONTROL_BUTTONS
                                                   data1:(key << 16) | (state << 8)
                                                   data2:-1];
            CGEventPost(kCGHIDEventTap, event.CGEvent);
        }
    }
    return true;
}
