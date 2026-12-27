// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointF>

#include <memory>

class QQmlApplicationEngine;
class QQuickWindow;

/**
 * Shows the deck above all windows, where its keys can be pressed with the mouse or a finger.
 * Never gets the keyboard, so hotkeys and text still go to the window that was in use.
 */
class ScreenDeck : public QObject
{
    Q_OBJECT
public:
    explicit ScreenDeck(QObject *parent = nullptr);
    ~ScreenDeck() override;

    /** Works on X11 and where Wayland has layers for windows, which GNOME does not. */
    static bool isSupported();

    bool isVisible() const;
    void setVisible(bool visible);

    /**
     * The window is dragged by the point @p start, and the pointer is at @p now, both seen from
     * the window. Follows it to the edges of the screen.
     */
    Q_INVOKABLE void drag(QPointF start, QPointF now);
    /** The end of that. Goes on to the screen that the pointer is on, and remembers the place. */
    Q_INVOKABLE void drop();
    Q_INVOKABLE void close();

Q_SIGNALS:
    void visibleChanged(bool visible);

private:
    QQuickWindow *window() const;
    void moveTo(QPoint place);

    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QPoint m_place; ///< on its screen
    QPoint m_start;
    QPoint m_pointer; ///< from the corner of the screen
    bool m_moving = false; ///< until the window was drawn in its new place
};
