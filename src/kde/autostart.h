// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

/** Whether the desktop starts the app at login. */
namespace Autostart
{
bool isEnabled();
/** Returns false if it could not be changed. */
bool setEnabled(bool enabled);
}
