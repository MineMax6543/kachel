// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QKeySequence>
#include <QObject>

#ifdef KACHEL_LINUX_DESKTOP
#include <QDBusObjectPath>
#include <QElapsedTimer>

#include <functional>
#include <memory>

class X11Keyboard;
#endif

/**
 * Presses keys in other apps. Wayland only allows this with the user's permission, which the
 * desktop asks for the first time; after that it recognises the token kept in a file. X11 allows
 * it to everybody, and so does Windows. macOS wants the user to allow it in its settings.
 */
class KeySender : public QObject
{
    Q_OBJECT
public:
    explicit KeySender(const QString &tokenFile, QObject *parent = nullptr);
    ~KeySender() override;

    /** Whether this system can do it at all. */
    static bool isSupported();

    /**
     * The keys of the first shortcut in @p sequence, modifiers first. Empty if unknown. They are
     * X11 names (keysyms) on Linux and numbers of its own on every other system.
     */
    static QList<int> keysyms(const QKeySequence &sequence);

    void press(const QList<int> &keys);
    void release(const QList<int> &keys);
    void type(const QString &text);

Q_SIGNALS:
    /** The user said no, or the desktop does not offer this. */
    void refused();

#ifdef KACHEL_LINUX_DESKTOP
private Q_SLOTS:
    void handleClosed();

private:
    enum class State { Closed, Opening, Open };
    struct Event {
        int key = 0;
        bool pressed = false;
    };
    using Response = std::function<void(const QVariantMap &)>;

    void send(const QList<Event> &events);
    void open();
    void selectDevices();
    void startSession();
    void fail(const QString &reason);
    void close();
    void request(const QString &method, const QVariantList &arguments, QVariantMap options, const Response &response);

    std::unique_ptr<X11Keyboard> m_x11;
    const QString m_tokenFile;
    State m_state = State::Closed;
    QDBusObjectPath m_session;
    QList<Event> m_queue;
    QElapsedTimer m_opening;
    int m_requests = 0;
#endif
};
