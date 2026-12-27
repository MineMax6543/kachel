// SPDX-License-Identifier: GPL-3.0-or-later
// Windows lets every app press keys, except in apps that run as administrator. It does not tell
// when that is why nothing happens.
#include "kde/keysender.h"

#include <windows.h>

namespace
{
/** Marks the keys that a small keyboard has twice. The rest of the number is the virtual key. */
constexpr int Extended = 0x100;

/** Keys that do not depend on the layout. 0 for the others. */
int namedKey(int key)
{
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return VK_F1 + (key - Qt::Key_F1);
    }
    switch (key) {
    case Qt::Key_Escape:
        return VK_ESCAPE;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return VK_TAB;
    case Qt::Key_Backspace:
        return VK_BACK;
    case Qt::Key_Return:
        return VK_RETURN;
    case Qt::Key_Enter:
        return VK_RETURN | Extended;
    case Qt::Key_Space:
        return VK_SPACE;
    case Qt::Key_Insert:
        return VK_INSERT | Extended;
    case Qt::Key_Delete:
        return VK_DELETE | Extended;
    case Qt::Key_Pause:
        return VK_PAUSE;
    case Qt::Key_Print:
        return VK_SNAPSHOT | Extended;
    case Qt::Key_Home:
        return VK_HOME | Extended;
    case Qt::Key_End:
        return VK_END | Extended;
    case Qt::Key_Left:
        return VK_LEFT | Extended;
    case Qt::Key_Up:
        return VK_UP | Extended;
    case Qt::Key_Right:
        return VK_RIGHT | Extended;
    case Qt::Key_Down:
        return VK_DOWN | Extended;
    case Qt::Key_PageUp:
        return VK_PRIOR | Extended;
    case Qt::Key_PageDown:
        return VK_NEXT | Extended;
    case Qt::Key_CapsLock:
        return VK_CAPITAL;
    case Qt::Key_NumLock:
        return VK_NUMLOCK | Extended;
    case Qt::Key_ScrollLock:
        return VK_SCROLL;
    case Qt::Key_Menu:
        return VK_APPS | Extended;
    case Qt::Key_Shift:
        return VK_LSHIFT;
    case Qt::Key_Control:
        return VK_LCONTROL;
    case Qt::Key_Alt:
        return VK_LMENU;
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
        return VK_LWIN | Extended;
    case Qt::Key_VolumeDown:
        return VK_VOLUME_DOWN | Extended;
    case Qt::Key_VolumeMute:
        return VK_VOLUME_MUTE | Extended;
    case Qt::Key_VolumeUp:
        return VK_VOLUME_UP | Extended;
    case Qt::Key_MediaPlay:
    case Qt::Key_MediaTogglePlayPause:
        return VK_MEDIA_PLAY_PAUSE | Extended;
    case Qt::Key_MediaStop:
        return VK_MEDIA_STOP | Extended;
    case Qt::Key_MediaPrevious:
        return VK_MEDIA_PREV_TRACK | Extended;
    case Qt::Key_MediaNext:
        return VK_MEDIA_NEXT_TRACK | Extended;
    default:
        return 0;
    }
}

/** The layout of the app that gets the keys. */
HKL layoutInFront()
{
    return GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
}

INPUT keyInput(WORD key, WORD scan, DWORD flags)
{
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.wScan = scan;
    input.ki.dwFlags = flags;
    return input;
}

INPUT keyInput(int key, bool pressed)
{
    const WORD code = WORD(key & 0xff);
    // Games look at the scan code only.
    const WORD scan = WORD(MapVirtualKeyExW(code, MAPVK_VK_TO_VSC, layoutInFront()));
    return keyInput(code, scan, (key & Extended ? KEYEVENTF_EXTENDEDKEY : 0) | (pressed ? 0 : KEYEVENTF_KEYUP));
}

bool sendAll(QList<INPUT> inputs)
{
    return inputs.isEmpty() || SendInput(UINT(inputs.size()), inputs.data(), sizeof(INPUT)) == UINT(inputs.size());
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
    int key = namedKey(wanted);
    if (key == 0 && wanted > 0 && wanted < 0x10000) {
        const SHORT found = VkKeyScanExW(QChar(wanted).toLower().unicode(), layoutInFront());
        if (found != -1) {
            key = found & 0xff;
            modifiers.setFlag(Qt::ShiftModifier, modifiers.testFlag(Qt::ShiftModifier) || (found & 0x100));
            modifiers.setFlag(Qt::ControlModifier, modifiers.testFlag(Qt::ControlModifier) || (found & 0x200));
            modifiers.setFlag(Qt::AltModifier, modifiers.testFlag(Qt::AltModifier) || (found & 0x400));
        } else if ((wanted >= Qt::Key_A && wanted <= Qt::Key_Z) || (wanted >= Qt::Key_0 && wanted <= Qt::Key_9)) {
            key = wanted; // such as Ctrl+C with a Greek layout
        }
    }
    if (key == 0) {
        return {};
    }
    QList<int> result;
    const std::pair<Qt::KeyboardModifier, int> names[] = {
        {Qt::ControlModifier, VK_LCONTROL},
        {Qt::AltModifier, VK_LMENU},
        {Qt::ShiftModifier, VK_LSHIFT},
        {Qt::MetaModifier, VK_LWIN | Extended},
    };
    for (const auto &[modifier, name] : names) {
        if (modifiers.testFlag(modifier) && name != key) {
            result.append(name);
        }
    }
    result.append(key);
    return result;
}

void KeySender::press(const QList<int> &keys)
{
    QList<INPUT> inputs;
    for (const int key : keys) {
        inputs.append(keyInput(key, true));
    }
    if (!sendAll(inputs)) {
        Q_EMIT refused();
    }
}

void KeySender::release(const QList<int> &keys)
{
    QList<INPUT> inputs;
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        inputs.append(keyInput(*it, false));
    }
    sendAll(inputs);
}

void KeySender::type(const QString &text)
{
    QList<INPUT> inputs;
    for (const QChar character : text) {
        if (character == u'\n' || character == u'\t') {
            const int key = character == u'\n' ? VK_RETURN : VK_TAB;
            inputs << keyInput(key, true) << keyInput(key, false);
        } else if (character != u'\r') {
            inputs << keyInput(0, character.unicode(), KEYEVENTF_UNICODE) << keyInput(0, character.unicode(), KEYEVENTF_UNICODE | KEYEVENTF_KEYUP);
        }
    }
    if (!sendAll(inputs)) {
        Q_EMIT refused();
    }
}
