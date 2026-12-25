// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QLatin1StringView>

/** Actions that the deck controller itself needs to know about. */
namespace CoreActions
{
inline constexpr QLatin1StringView Folder{"kachel.folder"};
inline constexpr QLatin1StringView Back{"kachel.folder.back"};
/** Setting of a folder key: the ID of the page it opens. */
inline constexpr QLatin1StringView FolderPage{"page"};
}
