// SPDX-License-Identifier: GPL-3.0-or-later
#include "portable/presence.h"
#include "portable/systemapps.h"

#include <QCoreApplication>
#include <QDir>

#include <windows.h>

#include <wtsapi32.h>

#include <algorithm>
#include <array>

using namespace Qt::StringLiterals;

namespace
{
DWORD processOf(HWND window)
{
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

/** Apps from the store live in windows of a program that belongs to Windows. */
BOOL CALLBACK findOtherProcess(HWND window, LPARAM result)
{
    auto &process = *reinterpret_cast<DWORD *>(result);
    if (const DWORD other = processOf(window); other != process) {
        process = other;
        return FALSE;
    }
    return TRUE;
}
}

std::optional<QString> Presence::appInFront()
{
    const HWND window = GetForegroundWindow();
    if (!window) {
        return {}; // while another one is on its way to the front
    }
    std::array<wchar_t, 64> name{};
    GetClassNameW(window, name.data(), int(name.size()));
    const QString kind = QString::fromWCharArray(name.data());
    if (kind == "Progman"_L1 || kind == "WorkerW"_L1) {
        return QString(); // the desktop
    }
    static const QStringList shell{u"Shell_TrayWnd"_s, u"Shell_SecondaryTrayWnd"_s, u"XamlExplorerHostIslandWindow"_s, u"TopLevelWindowForOverflowXamlIsland"_s};
    DWORD process = processOf(window);
    if (shell.contains(kind) || process == QCoreApplication::applicationPid()) {
        return {};
    }
    if (kind == "ApplicationFrameWindow"_L1) {
        EnumChildWindows(window, findOtherProcess, reinterpret_cast<LPARAM>(&process));
    }
    return SystemApps::ofProcess(process);
}

qint64 Presence::idleMilliseconds()
{
    LASTINPUTINFO last{sizeof(LASTINPUTINFO), 0};
    return GetLastInputInfo(&last) ? GetTickCount() - last.dwTime : 0; // right even when the counter starts again
}

bool Presence::isLocked()
{
    WTSINFOEXW *info = nullptr;
    DWORD size = 0;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx, reinterpret_cast<wchar_t **>(&info), &size)) {
        return false;
    }
    const bool locked = info->Level == 1 && info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
    WTSFreeMemory(info);
    return locked;
}
