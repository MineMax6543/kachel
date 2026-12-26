// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>
#include <QStringView>

/** Actions that the deck controller itself needs to know about. */
namespace CoreActions
{
inline constexpr QLatin1StringView Folder{"kachel.folder"};
inline constexpr QLatin1StringView Back{"kachel.folder.back"};
/** Setting of a folder key: the ID of the page it opens. */
inline constexpr QLatin1StringView FolderPage{"page"};
inline constexpr QLatin1StringView NextPage{"kachel.page.next"};
inline constexpr QLatin1StringView PreviousPage{"kachel.page.previous"};

// Made of other actions, which are their steps
inline constexpr QLatin1StringView Multi{"kachel.multi"};
inline constexpr QLatin1StringView MultiSwitch{"kachel.multi.switch"};
inline constexpr QLatin1StringView Random{"kachel.multi.random"};
inline constexpr QLatin1StringView KeyLogic{"kachel.keylogic"};
/** Of a dial, which does different things when it is turned left or right, pressed or touched. */
inline constexpr QLatin1StringView Dial{"kachel.dial"};
/** Only a step. */
inline constexpr QLatin1StringView Delay{"kachel.multi.delay"};

/** How many lists of steps an action has. */
inline int lanes(QStringView action)
{
    return action == Multi || action == Random ? 1 : action == MultiSwitch ? 2 : action == KeyLogic ? 3 : action == Dial ? 4 : 0;
}
}
