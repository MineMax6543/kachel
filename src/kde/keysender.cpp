// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/keysender.h"

#include "kde/desktoplink.h"
#include "kde/x11keyboard.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>

#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcSender, "kachel.keysender", QtInfoMsg)

namespace
{
const QString Portal = u"org.freedesktop.portal.Desktop"_s;
const QString PortalPath = u"/org/freedesktop/portal/desktop"_s;
const QString RemoteDesktop = u"org.freedesktop.portal.RemoteDesktop"_s;
constexpr uint Keyboard = 1;
constexpr uint UntilRevoked = 2;
/** Keys pressed before the desktop agreed are only sent if that took no longer than this. */
constexpr qint64 MaxDelay = 2000;

int keysym(int key)
{
    switch (key) {
    case Qt::Key_Escape:
        return XKB_KEY_Escape;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return XKB_KEY_Tab;
    case Qt::Key_Backspace:
        return XKB_KEY_BackSpace;
    case Qt::Key_Return:
        return XKB_KEY_Return;
    case Qt::Key_Enter:
        return XKB_KEY_KP_Enter;
    case Qt::Key_Insert:
        return XKB_KEY_Insert;
    case Qt::Key_Delete:
        return XKB_KEY_Delete;
    case Qt::Key_Pause:
        return XKB_KEY_Pause;
    case Qt::Key_Print:
        return XKB_KEY_Print;
    case Qt::Key_Home:
        return XKB_KEY_Home;
    case Qt::Key_End:
        return XKB_KEY_End;
    case Qt::Key_Left:
        return XKB_KEY_Left;
    case Qt::Key_Up:
        return XKB_KEY_Up;
    case Qt::Key_Right:
        return XKB_KEY_Right;
    case Qt::Key_Down:
        return XKB_KEY_Down;
    case Qt::Key_PageUp:
        return XKB_KEY_Page_Up;
    case Qt::Key_PageDown:
        return XKB_KEY_Page_Down;
    case Qt::Key_CapsLock:
        return XKB_KEY_Caps_Lock;
    case Qt::Key_NumLock:
        return XKB_KEY_Num_Lock;
    case Qt::Key_ScrollLock:
        return XKB_KEY_Scroll_Lock;
    case Qt::Key_Menu:
        return XKB_KEY_Menu;
    case Qt::Key_Shift:
        return XKB_KEY_Shift_L;
    case Qt::Key_Control:
        return XKB_KEY_Control_L;
    case Qt::Key_Alt:
        return XKB_KEY_Alt_L;
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
        return XKB_KEY_Super_L;
    case Qt::Key_VolumeDown:
        return XKB_KEY_XF86AudioLowerVolume;
    case Qt::Key_VolumeMute:
        return XKB_KEY_XF86AudioMute;
    case Qt::Key_VolumeUp:
        return XKB_KEY_XF86AudioRaiseVolume;
    case Qt::Key_MediaPlay:
    case Qt::Key_MediaTogglePlayPause:
        return XKB_KEY_XF86AudioPlay;
    case Qt::Key_MediaStop:
        return XKB_KEY_XF86AudioStop;
    case Qt::Key_MediaPrevious:
        return XKB_KEY_XF86AudioPrev;
    case Qt::Key_MediaNext:
        return XKB_KEY_XF86AudioNext;
    default:
        break;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35) {
        return XKB_KEY_F1 + (key - Qt::Key_F1);
    }
    if (key > 0 && key < 0x01000000) {
        // Qt names letter keys by their capital, but the key itself gives the small one.
        return int(xkb_utf32_to_keysym(QChar::toLower(char32_t(key))));
    }
    return 0;
}

QString readToken(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

void writeToken(const QString &path, const QString &token)
{
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        file.write(token.toUtf8());
        file.commit();
    }
}

/** Waits for the answer to one request to the portal, then deletes itself. */
class PortalRequest : public QObject
{
    Q_OBJECT
public:
    PortalRequest(const QString &path, QObject *parent)
        : QObject(parent)
    {
        QDBusConnection::sessionBus().connect(Portal, path, u"org.freedesktop.portal.Request"_s, u"Response"_s, this, SLOT(handleResponse(uint, QVariantMap)));
    }

Q_SIGNALS:
    void answered(bool agreed, const QVariantMap &results);

private Q_SLOTS:
    void handleResponse(uint code, const QVariantMap &results)
    {
        Q_EMIT answered(code == 0, results);
        deleteLater();
    }
};
}

KeySender::KeySender(const QString &tokenFile, QObject *parent)
    : QObject(parent)
    , m_tokenFile(tokenFile)
{
}

bool KeySender::isSupported()
{
    return true;
}

KeySender::~KeySender()
{
    close();
}

void KeySender::close()
{
    if (!m_session.path().isEmpty()) {
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(Portal, m_session.path(), u"org.freedesktop.portal.Session"_s, u"Close"_s), QDBus::Block, 500);
    }
    handleClosed();
}

QList<int> KeySender::keysyms(const QKeySequence &sequence)
{
    if (sequence.isEmpty()) {
        return {};
    }
    const QKeyCombination keys = sequence[0];
    const int key = keysym(keys.key());
    if (key == 0) {
        return {};
    }
    QList<int> result;
    const std::pair<Qt::KeyboardModifier, int> modifiers[] = {
        {Qt::ControlModifier, XKB_KEY_Control_L},
        {Qt::AltModifier, XKB_KEY_Alt_L},
        {Qt::ShiftModifier, XKB_KEY_Shift_L},
        {Qt::MetaModifier, XKB_KEY_Super_L},
    };
    for (const auto &[modifier, name] : modifiers) {
        if (keys.keyboardModifiers().testFlag(modifier) && name != key) {
            result.append(name);
        }
    }
    result.append(key);
    return result;
}

void KeySender::press(const QList<int> &keys)
{
    QList<Event> events;
    for (const int key : keys) {
        events.append({key, true});
    }
    send(events);
}

void KeySender::release(const QList<int> &keys)
{
    QList<Event> events;
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        events.append({*it, false});
    }
    send(events);
}

void KeySender::type(const QString &text)
{
    QList<Event> events;
    const auto characters = text.toUcs4();
    for (const uint character : characters) {
        const int key = character == '\n' ? XKB_KEY_Return : character == '\t' ? XKB_KEY_Tab : int(xkb_utf32_to_keysym(character));
        if (key != 0) {
            events.append({key, true});
            events.append({key, false});
        }
    }
    send(events);
}

void KeySender::send(const QList<Event> &events)
{
    if (DesktopLink::isX11()) {
        if (!m_x11) {
            m_x11 = std::make_unique<X11Keyboard>();
        }
        QList<X11Keyboard::Event> keys;
        for (const Event &event : events) {
            keys.append({event.key, event.pressed});
        }
        m_x11->send(keys);
        return;
    }
    if (m_state != State::Open) {
        m_queue += events;
        if (m_state == State::Closed) {
            open();
        }
        return;
    }
    for (const Event &event : events) {
        QDBusMessage message = QDBusMessage::createMethodCall(Portal, PortalPath, RemoteDesktop, u"NotifyKeyboardKeysym"_s);
        message.setArguments({QVariant::fromValue(m_session), QVariantMap(), event.key, event.pressed ? 1U : 0U});
        QDBusConnection::sessionBus().asyncCall(message);
    }
}

void KeySender::request(const QString &method, const QVariantList &arguments, QVariantMap options, const Response &response)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // The portal answers with a signal from an address that follows from our name and a token.
    // Listening must begin before asking, or the answer could be missed.
    const QString token = u"kachel%1"_s.arg(++m_requests);
    const QString sender = bus.baseService().sliced(1).replace(u'.', u'_');
    auto *answer = new PortalRequest(u"%1/request/%2/%3"_s.arg(PortalPath, sender, token), this);
    connect(answer, &PortalRequest::answered, this, [this, method, response](bool agreed, const QVariantMap &results) {
        agreed ? response(results) : fail(method + " was refused"_L1);
    });
    options.insert(u"handle_token"_s, token);
    QDBusMessage message = QDBusMessage::createMethodCall(Portal, PortalPath, RemoteDesktop, method);
    message.setArguments(arguments + QVariantList{options});
    auto *call = new QDBusPendingCallWatcher(bus.asyncCall(message), answer);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call, answer] {
        if (call->isError()) {
            fail(call->error().message());
            answer->deleteLater();
        }
    });
}

void KeySender::open()
{
    m_state = State::Opening;
    m_opening.start();
    request(u"CreateSession"_s, {}, {{u"session_handle_token"_s, u"kachel%1"_s.arg(m_requests)}}, [this](const QVariantMap &results) {
        const QVariant handle = results[u"session_handle"_s];
        m_session = handle.canConvert<QDBusObjectPath>() ? handle.value<QDBusObjectPath>() : QDBusObjectPath(handle.toString());
        QDBusConnection::sessionBus().connect(Portal, m_session.path(), u"org.freedesktop.portal.Session"_s, u"Closed"_s, this, SLOT(handleClosed()));
        selectDevices();
    });
}

void KeySender::selectDevices()
{
    QVariantMap options{{u"types"_s, Keyboard}, {u"persist_mode"_s, UntilRevoked}};
    if (const QString token = readToken(m_tokenFile); !token.isEmpty()) {
        options.insert(u"restore_token"_s, token);
    }
    request(u"SelectDevices"_s, {QVariant::fromValue(m_session)}, options, [this](const QVariantMap &) {
        startSession();
    });
}

void KeySender::startSession()
{
    request(u"Start"_s, {QVariant::fromValue(m_session), QString()}, {}, [this](const QVariantMap &results) {
        if (const QString token = results[u"restore_token"_s].toString(); !token.isEmpty()) {
            writeToken(m_tokenFile, token); // every token works once
        }
        m_state = State::Open;
        const QList<Event> queue = std::exchange(m_queue, {});
        // After a question to the user, another window may be in front than the one that was meant.
        if (m_opening.elapsed() <= MaxDelay) {
            send(queue);
        }
    });
}

void KeySender::fail(const QString &reason)
{
    qCWarning(lcSender).noquote() << "Keys cannot be sent:" << reason;
    close();
    Q_EMIT refused();
}

void KeySender::handleClosed()
{
    if (!m_session.path().isEmpty()) {
        QDBusConnection::sessionBus().disconnect(Portal, m_session.path(), u"org.freedesktop.portal.Session"_s, u"Closed"_s, this, SLOT(handleClosed()));
    }
    m_session = {};
    m_state = State::Closed;
    m_queue.clear();
}

#include "keysender.moc"
