// SPDX-License-Identifier: GPL-3.0-or-later
// Windows and macOS pass the media keys on to the player. What it plays is not known yet.
#include "kde/mediaplayers.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace Qt::StringLiterals;

class RemotePlayer
{
};

MediaPlayers::MediaPlayers(QObject *parent)
    : QObject(parent)
{
}

MediaPlayers::~MediaPlayers() = default;

void MediaPlayers::start()
{
}

std::optional<MediaPlayers::Track> MediaPlayers::current() const
{
    return {};
}

#ifdef Q_OS_WIN
bool MediaPlayers::send(const QString &command)
{
    const WORD key = command == "Next"_L1 ? VK_MEDIA_NEXT_TRACK : command == "Previous"_L1 ? VK_MEDIA_PREV_TRACK : command == "Stop"_L1 ? VK_MEDIA_STOP : VK_MEDIA_PLAY_PAUSE;
    INPUT inputs[2]{};
    for (INPUT &input : inputs) {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = key;
        input.ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    }
    inputs[1].ki.dwFlags |= KEYEVENTF_KEYUP;
    return SendInput(2, inputs, sizeof(INPUT)) == 2;
}
#elif !defined(Q_OS_MACOS)
bool MediaPlayers::send(const QString &)
{
    return false;
}
#endif
