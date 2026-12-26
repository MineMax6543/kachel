// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/deckapp.h"
#include "kde/installedapps.h"
#include "kde/windowlist.h"

/** Shows all open windows. Pressing one brings it to the front, or minimizes it if it is there. */
class WindowsApp : public DeckApp
{
    Q_OBJECT
public:
    /** @p windows must outlive this, and be started. */
    explicit WindowsApp(WindowList *windows, QObject *parent = nullptr);

    void start() override;
    void press(const QString &key) override;

private:
    void publish();
    ViewKey draw(const WindowList::Window &window);

    WindowList *const m_windows;
    QHash<QString, InstalledApps::Info> m_known; ///< by what the window says about its app
};
