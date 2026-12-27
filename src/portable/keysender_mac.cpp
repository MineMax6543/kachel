// SPDX-License-Identifier: GPL-3.0-or-later
// macOS throws the keys away until the user allows Kachel to control the computer. Play, volume
// and the like are no keys for it.
#include "kde/keysender.h"

#include <Carbon/Carbon.h>

#include <memory>
#include <optional>

namespace
{
template<typename T>
struct ReleaseObject {
    using pointer = T;
    void operator()(T object) const
    {
        CFRelease(object);
    }
};
template<typename T>
using Owned = std::unique_ptr<T, ReleaseObject<T>>;

/** Keys that do not depend on the layout. */
std::optional<int> namedKey(int key)
{
    static constexpr int functionKeys[] = {kVK_F1,  kVK_F2,  kVK_F3,  kVK_F4,  kVK_F5,  kVK_F6,  kVK_F7,  kVK_F8,  kVK_F9,  kVK_F10,
                                           kVK_F11, kVK_F12, kVK_F13, kVK_F14, kVK_F15, kVK_F16, kVK_F17, kVK_F18, kVK_F19, kVK_F20};
    if (key >= Qt::Key_F1 && key <= Qt::Key_F20) {
        return functionKeys[key - Qt::Key_F1];
    }
    switch (key) {
    case Qt::Key_Escape:
        return kVK_Escape;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return kVK_Tab;
    case Qt::Key_Backspace:
        return kVK_Delete;
    case Qt::Key_Return:
        return kVK_Return;
    case Qt::Key_Enter:
        return kVK_ANSI_KeypadEnter;
    case Qt::Key_Space:
        return kVK_Space;
    case Qt::Key_Insert:
    case Qt::Key_Help:
        return kVK_Help;
    case Qt::Key_Delete:
        return kVK_ForwardDelete;
    case Qt::Key_Home:
        return kVK_Home;
    case Qt::Key_End:
        return kVK_End;
    case Qt::Key_Left:
        return kVK_LeftArrow;
    case Qt::Key_Up:
        return kVK_UpArrow;
    case Qt::Key_Right:
        return kVK_RightArrow;
    case Qt::Key_Down:
        return kVK_DownArrow;
    case Qt::Key_PageUp:
        return kVK_PageUp;
    case Qt::Key_PageDown:
        return kVK_PageDown;
    case Qt::Key_CapsLock:
        return kVK_CapsLock;
    case Qt::Key_Shift:
        return kVK_Shift;
    case Qt::Key_Control: // Qt calls the command key by this name, so that shortcuts are the same everywhere
        return kVK_Command;
    case Qt::Key_Alt:
        return kVK_Option;
    case Qt::Key_Meta:
        return kVK_Control;
    default:
        return {};
    }
}

struct Place {
    int key;
    bool shift;
};

/** Where a layout has a character. */
std::optional<Place> findKey(char16_t character, TISInputSourceRef source)
{
    const auto data = source ? static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData)) : nullptr;
    if (!data) {
        return {};
    }
    const auto layout = reinterpret_cast<const UCKeyboardLayout *>(CFDataGetBytePtr(data));
    for (const bool shift : {false, true}) {
        for (int key = 0; key < 128; ++key) {
            UInt32 deadKeys = 0;
            UniChar text[4];
            UniCharCount length = 0;
            const OSStatus status = UCKeyTranslate(layout, UInt16(key), kUCKeyActionDown, shift ? shiftKey >> 8 : 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &deadKeys, 4, &length, text);
            if (status == noErr && length == 1 && text[0] == character) {
                return Place{key, shift};
            }
        }
    }
    return {};
}

std::optional<Place> findKey(char16_t character)
{
    if (const auto place = findKey(character, Owned<TISInputSourceRef>(TISCopyCurrentKeyboardLayoutInputSource()).get())) {
        return place;
    }
    // Such as Command+C with a Greek layout
    return findKey(character, Owned<TISInputSourceRef>(TISCopyCurrentASCIICapableKeyboardLayoutInputSource()).get());
}

CGEventFlags flagOf(int key)
{
    switch (key) {
    case kVK_Command:
        return kCGEventFlagMaskCommand;
    case kVK_Shift:
        return kCGEventFlagMaskShift;
    case kVK_Option:
        return kCGEventFlagMaskAlternate;
    case kVK_Control:
        return kCGEventFlagMaskControl;
    default:
        return 0;
    }
}

void post(int key, bool pressed, CGEventFlags modifiers)
{
    const Owned<CGEventRef> event(CGEventCreateKeyboardEvent(nullptr, CGKeyCode(key), pressed));
    if (event) {
        // Arrows and the like have marks of their own.
        const CGEventFlags own = CGEventGetFlags(event.get()) & (kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskNumericPad);
        CGEventSetFlags(event.get(), own | modifiers);
        CGEventPost(kCGHIDEventTap, event.get());
    }
}

/** Asks the user the first time. */
bool isAllowed()
{
    static bool asked = false;
    const void *names[] = {kAXTrustedCheckOptionPrompt};
    const void *values[] = {asked ? kCFBooleanFalse : kCFBooleanTrue};
    const Owned<CFDictionaryRef> options(CFDictionaryCreate(nullptr, names, values, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    asked = true;
    return AXIsProcessTrustedWithOptions(options.get());
}
}

KeySender::KeySender(const QString &, QObject *parent)
    : QObject(parent)
{
}

KeySender::~KeySender() = default;

bool KeySender::isSupported()
{
    return true;
}

QList<int> KeySender::keysyms(const QKeySequence &sequence)
{
    if (sequence.isEmpty()) {
        return {};
    }
    const int wanted = sequence[0].key();
    Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
    std::optional<int> key = namedKey(wanted);
    if (!key && wanted > 0 && wanted < 0x10000) {
        if (const auto place = findKey(QChar(wanted).toLower().unicode())) {
            key = place->key;
            modifiers.setFlag(Qt::ShiftModifier, modifiers.testFlag(Qt::ShiftModifier) || place->shift);
        }
    }
    if (!key) {
        return {};
    }
    QList<int> result;
    const std::pair<Qt::KeyboardModifier, int> names[] = {
        {Qt::MetaModifier, kVK_Control},
        {Qt::AltModifier, kVK_Option},
        {Qt::ShiftModifier, kVK_Shift},
        {Qt::ControlModifier, kVK_Command},
    };
    for (const auto &[modifier, name] : names) {
        if (modifiers.testFlag(modifier) && name != *key) {
            result.append(name);
        }
    }
    result.append(*key);
    return result;
}

void KeySender::press(const QList<int> &keys)
{
    if (!isAllowed()) {
        Q_EMIT refused();
        return;
    }
    CGEventFlags modifiers = 0;
    for (const int key : keys) {
        modifiers |= flagOf(key);
        post(key, true, modifiers);
    }
}

void KeySender::release(const QList<int> &keys)
{
    CGEventFlags modifiers = 0;
    for (const int key : keys) {
        modifiers |= flagOf(key);
    }
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        modifiers &= ~flagOf(*it);
        post(*it, false, modifiers);
    }
}

void KeySender::type(const QString &text)
{
    if (!isAllowed()) {
        Q_EMIT refused();
        return;
    }
    const auto characters = text.toUcs4();
    for (const uint character : characters) {
        if (character == '\n' || character == '\t') {
            const int key = character == '\n' ? kVK_Return : kVK_Tab;
            post(key, true, 0);
            post(key, false, 0);
            continue;
        }
        const QString one = QString::fromUcs4(reinterpret_cast<const char32_t *>(&character), 1);
        for (const bool pressed : {true, false}) {
            const Owned<CGEventRef> event(CGEventCreateKeyboardEvent(nullptr, 0, pressed));
            if (event) {
                CGEventSetFlags(event.get(), CGEventFlags(0));
                CGEventKeyboardSetUnicodeString(event.get(), UniCharCount(one.size()), reinterpret_cast<const UniChar *>(one.utf16()));
                CGEventPost(kCGHIDEventTap, event.get());
            }
        }
    }
}
