// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "kde/desktoplink.h"

#include <QHash>
#include <QTimer>

struct xcb_connection_t;

/** Talks to the window manager as described in https://specifications.freedesktop.org/wm-spec/. */
class X11Link : public DesktopLink
{
    Q_OBJECT
public:
    X11Link();
    ~X11Link() override;

    /** Whether the window manager is the one of Plasma, which has better ways. */
    bool isKWin() const;

    bool isConnected() const override;
    QList<Window> windows() const override;
    void activate(const QString &window) override;
    void minimize(const QString &window) override;
    QList<Workspace> workspaces() const override;
    void switchTo(const QString &workspace) override;
    void step(int by) override;

private:
    void handleEvents();
    /** The only place that waits for answers. Events that come with them would be missed elsewhere. */
    void read();

    uint atom(const char *name) const;
    QByteArray property(uint window, const char *name, uint length = 1024) const;
    QList<uint> numbers(uint window, const char *name) const;
    QString text(uint window, const char *name) const;
    /** Asks the window manager for something. */
    void ask(uint window, const char *what, const QList<uint> &data);

    xcb_connection_t *m_connection = nullptr;
    uint m_root = 0;
    mutable QHash<QByteArray, uint> m_atoms;
    QList<Window> m_windows;
    QList<Workspace> m_workspaces;
    int m_workspace = 0; ///< the one that is shown
    QHash<QString, uint> m_places; ///< the workspace of each window
    QList<uint> m_watched;
    QTimer m_read;
};
