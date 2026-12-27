// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QObject>

#include <memory>

/**
 * Windows and virtual desktops where KWin does not manage them: on X11 through the rules that all
 * window managers share, and in GNOME through an extension that comes with Kachel.
 */
class DesktopLink : public QObject
{
    Q_OBJECT
public:
    struct Window {
        QString id;
        QString title;
        QString app; ///< name of its desktop file; may be empty
        QString windowClass;
        QString desktop; ///< name of its virtual desktop, if there are several and it is on one
        bool active = false;
        bool minimized = false;
    };
    struct Workspace {
        QString id;
        QString name;
    };

    /** Null where KWin does all this, and where nothing is known to do it. */
    static DesktopLink *instance();
    /** An X11 session. Apps that only run on X11 inside of a Wayland session do not count. */
    static bool isX11();
    static bool isGnome();

    /** Whether the other side is there. It may come and go. */
    virtual bool isConnected() const = 0;

    /** In the order in which they were opened. */
    virtual QList<Window> windows() const = 0;
    virtual void activate(const QString &window) = 0;
    virtual void minimize(const QString &window) = 0;

    virtual QList<Workspace> workspaces() const = 0;
    virtual void switchTo(const QString &workspace) = 0;
    /** Goes some workspaces on, and from the last to the first. */
    virtual void step(int by) = 0;

    /** The one in front. Empty if there is none. */
    Window active() const;

Q_SIGNALS:
    /** Something about the windows is different, also which one is in front. */
    void changed();

protected:
    using QObject::QObject;
};
