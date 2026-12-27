// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/screendeck.h"

#include "kde/desktoplink.h"

#include <KConfigGroup>
#include <KLocalizedQmlContext>
#include <KSharedConfig>
#ifdef KACHEL_LINUX_DESKTOP
#include <LayerShellQt/Window>
#endif

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>

#ifdef KACHEL_LINUX_DESKTOP
#include <wayland-client.h>
#endif

#include <algorithm>

using namespace Qt::StringLiterals;

static KConfigGroup state()
{
    return KSharedConfig::openStateConfig(u"kachelstaterc"_s)->group(u"ScreenDeck"_s);
}

#ifdef KACHEL_LINUX_DESKTOP
/** Whether the compositor can put windows above all others. */
static bool hasLayers()
{
    const auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!app || !app->display()) {
        return false;
    }
    // Asked on a queue of its own, so that nothing meant for Qt gets lost.
    bool found = false;
    wl_event_queue *queue = wl_display_create_queue(app->display());
    auto *display = static_cast<wl_display *>(wl_proxy_create_wrapper(app->display()));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(display), queue);
    wl_registry *registry = wl_display_get_registry(display);
    static constexpr wl_registry_listener Listener{
        .global = [](void *data, wl_registry *, uint32_t, const char *interface, uint32_t) {
            if (qstrcmp(interface, "zwlr_layer_shell_v1") == 0) {
                *static_cast<bool *>(data) = true;
            }
        },
        .global_remove = [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry_add_listener(registry, &Listener, &found);
    wl_display_roundtrip_queue(app->display(), queue);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(display);
    wl_event_queue_destroy(queue);
    return found;
}
#endif

/** Whether apps may say where their windows go. Only Wayland needs layers for that. */
static bool isPlaceable()
{
#ifdef KACHEL_LINUX_DESKTOP
    return DesktopLink::isX11();
#else
    return true;
#endif
}

ScreenDeck::ScreenDeck(QObject *parent)
    : QObject(parent)
{
}

ScreenDeck::~ScreenDeck() = default;

bool ScreenDeck::isSupported()
{
#ifdef KACHEL_LINUX_DESKTOP
    static const bool supported = isPlaceable() || hasLayers();
    return supported;
#else
    return true;
#endif
}

QQuickWindow *ScreenDeck::window() const
{
    return m_engine ? qobject_cast<QQuickWindow *>(m_engine->rootObjects().value(0)) : nullptr;
}

bool ScreenDeck::isVisible() const
{
    return m_engine != nullptr;
}

void ScreenDeck::close()
{
    setVisible(false);
}

void ScreenDeck::setVisible(bool visible)
{
    if (visible == isVisible() || (visible && !isSupported())) {
        return;
    }
    if (!visible) {
        window()->hide();
        m_engine.release()->deleteLater(); // it may be a button in the window that closes it
        Q_EMIT visibleChanged(false);
        return;
    }
    m_engine = std::make_unique<QQmlApplicationEngine>();
    KLocalization::setupLocalizedContext(m_engine.get());
    m_engine->setInitialProperties({{u"place"_s, QVariant::fromValue(this)}});
    m_engine->loadFromModule("org.kachel.ui", "ScreenDeck");
    QQuickWindow *const window = this->window();
    if (!window) {
        m_engine.reset();
        return;
    }
    const KConfigGroup config = state();
    const QString name = config.readEntry("screen", QString());
    const auto screens = QGuiApplication::screens();
    const auto known = std::ranges::find(screens, name, &QScreen::name);
    window->setScreen(known == screens.end() ? QGuiApplication::primaryScreen() : *known);

    if (isPlaceable()) {
        window->setFlags(window->flags() | Qt::WindowStaysOnTopHint | Qt::Tool);
    }
#ifdef KACHEL_LINUX_DESKTOP
    else {
        auto *layer = LayerShellQt::Window::get(window);
        layer->setScope(u"kachel-deck"_s);
        layer->setLayer(LayerShellQt::Window::LayerTop);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layer->setAnchors({LayerShellQt::Window::AnchorTop, LayerShellQt::Window::AnchorLeft});
        layer->setExclusiveZone(-1); // places are counted from the edges of the screen, not of panels
    }
#endif

    // In the middle at first
    const QSize room = window->screen()->availableSize() - window->size();
    moveTo(config.readEntry("position", QPoint(room.width() / 2, room.height() / 2)));
    m_moving = false;
    // A deck with more keys must not hang over the edge.
    const auto stay = [this] {
        moveTo(m_place);
    };
    connect(window, &QWindow::widthChanged, this, stay);
    connect(window, &QWindow::heightChanged, this, stay);
    connect(window, &QQuickWindow::frameSwapped, this, [this] {
        m_moving = false;
    }, Qt::QueuedConnection);
    // The screen may be unplugged.
    connect(window, &QWindow::visibleChanged, this, [this] {
        if (const QQuickWindow *window = this->window(); window && !window->isVisible()) {
            setVisible(false);
        }
    }, Qt::QueuedConnection);
    window->show();
    Q_EMIT visibleChanged(true);
}

void ScreenDeck::moveTo(QPoint place)
{
    QQuickWindow *const window = this->window();
    if (!window) {
        return;
    }
    const QSize room = window->screen()->size() - window->size();
    m_place = QPoint(std::clamp(place.x(), 0, std::max(room.width(), 0)), std::clamp(place.y(), 0, std::max(room.height(), 0)));
    if (isPlaceable()) {
        window->setPosition(window->screen()->geometry().topLeft() + m_place);
    }
#ifdef KACHEL_LINUX_DESKTOP
    else {
        LayerShellQt::Window::get(window)->setMargins(QMargins(m_place.x(), m_place.y(), 0, 0));
    }
#endif
    m_moving = true;
    window->update();
}

void ScreenDeck::drag(QPointF start, QPointF now)
{
    // The pointer is measured from the window, so it only counts again once that has moved.
    if (!m_moving) {
        m_start = start.toPoint();
        m_pointer = m_place + now.toPoint();
        moveTo(m_pointer - m_start);
    }
}

void ScreenDeck::drop()
{
    QQuickWindow *const window = this->window();
    if (!window) {
        return;
    }
    const QPoint pointer = window->screen()->geometry().topLeft() + m_pointer;
    if (QScreen *other = QGuiApplication::screenAt(pointer); other && other != window->screen()) {
        window->hide(); // a layer stays on its screen for as long as it is shown
        window->setScreen(other);
        moveTo(pointer - other->geometry().topLeft() - m_start);
        window->show();
        m_moving = false;
    }
    KConfigGroup config = state();
    config.writeEntry("position", m_place);
    config.writeEntry("screen", window->screen()->name());
    config.sync();
}
