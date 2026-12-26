// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDBusContext>
#include <QList>
#include <QObject>

#include <memory>

class KWinScript;

/** The windows that the taskbar would show, on all virtual desktops. */
class WindowList : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kachel.WindowList")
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

    explicit WindowList(QObject *parent = nullptr);
    ~WindowList() override;

    void start();
    void stop();
    /** In the order in which they were opened. */
    const QList<Window> &windows() const;
    /** Whether KWin has answered. */
    bool isKnown() const;

    /** Brings a window to the front, wherever it is. */
    void activate(const QString &id);
    /** Minimizes a window, or brings a minimized one back. */
    void toggleMinimized(const QString &id);

    /** Called by the script, with a JSON list. */
    Q_SCRIPTABLE void report(const QString &windows);

Q_SIGNALS:
    void changed();

private:
    std::unique_ptr<KWinScript> m_script;
    QList<Window> m_windows;
    bool m_known = false;
};
