// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/desktoplink.h"

/** The other end is data/gnome-shell/extension.js, which runs inside of GNOME Shell. */
class GnomeLink : public DesktopLink
{
    Q_OBJECT
public:
    static constexpr QLatin1StringView Extension{"kachel@minemax6543.github.io"};

    GnomeLink();

    bool isConnected() const override;
    QList<Window> windows() const override;
    void activate(const QString &window) override;
    void minimize(const QString &window) override;
    QList<Workspace> workspaces() const override;
    void switchTo(const QString &workspace) override;
    void step(int by) override;

    enum class State {
        On,
        Off,
        Unknown, ///< GNOME has not seen it yet: it is not installed, or only since the last login
    };
    /** Waits for the answer. */
    static State extensionState();
    static void enableExtension();

private Q_SLOTS:
    void refresh();

private:
    QList<Window> m_windows;
    QList<Workspace> m_workspaces;
    bool m_connected = false;
    int m_request = 0;
};
