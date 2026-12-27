// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

struct xcb_connection_t;
struct xkb_context;
struct xkb_keymap;

/** Presses keys through the X server, which asks nobody for permission. */
class X11Keyboard : public QObject
{
    Q_OBJECT
public:
    struct Event {
        int key = 0; ///< keysym
        bool pressed = false;
    };

    explicit X11Keyboard(QObject *parent = nullptr);
    ~X11Keyboard() override;

    bool isConnected() const;
    /** Presses are sent in this order, but maybe a moment later. */
    void send(const QList<Event> &events);

private:
    /** A key and what has to be held with it. */
    struct Place {
        uint8_t code = 0;
        QList<uint8_t> modifiers;
    };

    void next();
    /** Reads which keys the layout in use has. */
    void loadLayout();
    Place find(int key) const;
    uint8_t codeOf(int key) const;
    /** Gives a key that the layout does not use a new meaning. 0 if there is none. */
    uint8_t borrow(int key);
    void giveBack();
    void fake(uint8_t code, bool pressed);

    xcb_connection_t *m_connection = nullptr;
    xkb_context *m_context = nullptr;
    xkb_keymap *m_keymap = nullptr;
    uint m_layout = 0;
    int m_device = -1;
    QList<uint8_t> m_unused;
    QHash<int, uint8_t> m_borrowed;
    qsizetype m_nextUnused = 0;
    QHash<int, Place> m_held;
    QList<Event> m_queue;
    QTimer m_wait; ///< while apps learn what a borrowed key means now
    QTimer m_giveBack;
};
