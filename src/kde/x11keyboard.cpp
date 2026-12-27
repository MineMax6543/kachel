// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/x11keyboard.h"

#include <xcb/xcb.h>
#include <xcb/xtest.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon-x11.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>

using namespace std::chrono_literals;

X11Keyboard::X11Keyboard(QObject *parent)
    : QObject(parent)
    , m_connection(xcb_connect(nullptr, nullptr))
    , m_context(xkb_context_new(XKB_CONTEXT_NO_FLAGS))
{
    if (isConnected() && xkb_x11_setup_xkb_extension(m_connection, XKB_X11_MIN_MAJOR_XKB_VERSION, XKB_X11_MIN_MINOR_XKB_VERSION, XKB_X11_SETUP_XKB_EXTENSION_NO_FLAGS, nullptr, nullptr, nullptr, nullptr)) {
        m_device = xkb_x11_get_core_keyboard_device_id(m_connection);
    }
    m_wait.setSingleShot(true);
    m_wait.setInterval(30ms);
    connect(&m_wait, &QTimer::timeout, this, &X11Keyboard::next);
    m_giveBack.setSingleShot(true);
    m_giveBack.setInterval(1s);
    connect(&m_giveBack, &QTimer::timeout, this, &X11Keyboard::giveBack);
}

X11Keyboard::~X11Keyboard()
{
    if (isConnected()) {
        for (const Place &place : std::as_const(m_held)) {
            fake(place.code, false);
        }
        giveBack();
    }
    xkb_keymap_unref(m_keymap);
    xkb_context_unref(m_context);
    xcb_disconnect(m_connection);
}

bool X11Keyboard::isConnected() const
{
    return !xcb_connection_has_error(m_connection);
}

void X11Keyboard::send(const QList<Event> &events)
{
    m_queue += events;
    if (!m_wait.isActive()) {
        next();
    }
}

void X11Keyboard::loadLayout()
{
    xkb_keymap_unref(m_keymap);
    m_keymap = m_device < 0 ? nullptr : xkb_x11_keymap_new_from_device(m_context, m_connection, m_device, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!m_keymap) {
        return;
    }
    xkb_state *state = xkb_x11_state_new_from_device(m_keymap, m_connection, m_device);
    m_layout = state ? xkb_state_serialize_layout(state, XKB_STATE_LAYOUT_EFFECTIVE) : 0;
    xkb_state_unref(state);
    if (m_borrowed.isEmpty()) {
        m_unused.clear();
        for (xkb_keycode_t code = xkb_keymap_max_keycode(m_keymap); code >= xkb_keymap_min_keycode(m_keymap) && code > 0; --code) {
            if (code < 256 && xkb_keymap_num_layouts_for_key(m_keymap, code) == 0) {
                m_unused.append(uint8_t(code));
            }
        }
    }
}

uint8_t X11Keyboard::codeOf(int key) const
{
    return find(key).code;
}

X11Keyboard::Place X11Keyboard::find(int key) const
{
    if (!m_keymap) {
        return {};
    }
    const auto modifier = [this](const char *name) -> xkb_mod_mask_t {
        const xkb_mod_index_t index = xkb_keymap_mod_get_index(m_keymap, name);
        return index == XKB_MOD_INVALID ? 0 : 1U << index;
    };
    const xkb_mod_mask_t shift = modifier(XKB_MOD_NAME_SHIFT);
    const xkb_mod_mask_t third = modifier("Mod5");
    const xkb_keycode_t last = std::min<xkb_keycode_t>(xkb_keymap_max_keycode(m_keymap), 255);
    // Keys that need no other one first
    for (uint level = 0; level < 4; ++level) {
        for (xkb_keycode_t code = xkb_keymap_min_keycode(m_keymap); code <= last; ++code) {
            const uint layouts = xkb_keymap_num_layouts_for_key(m_keymap, code);
            if (layouts == 0) {
                continue;
            }
            const uint layout = m_layout < layouts ? m_layout : 0;
            const xkb_keysym_t *names = nullptr;
            if (level >= xkb_keymap_num_levels_for_key(m_keymap, code, layout) || xkb_keymap_key_get_syms_by_level(m_keymap, code, layout, level, &names) != 1 || int(names[0]) != key) {
                continue;
            }
            if (level == 0) {
                return {uint8_t(code), {}};
            }
            xkb_mod_mask_t masks[8];
            const size_t count = xkb_keymap_key_get_mods_for_level(m_keymap, code, layout, level, masks, std::size(masks));
            for (size_t i = 0; i < count; ++i) {
                if ((masks[i] & ~(shift | third)) != 0) {
                    continue; // such as Caps Lock
                }
                Place place{uint8_t(code), {}};
                bool complete = true;
                for (const auto &[mask, name] : {std::pair(shift, XKB_KEY_Shift_L), std::pair(third, XKB_KEY_ISO_Level3_Shift)}) {
                    if (masks[i] & mask) {
                        const uint8_t held = codeOf(name);
                        complete = complete && held != 0;
                        place.modifiers.append(held);
                    }
                }
                if (complete) {
                    return place;
                }
            }
        }
    }
    return {};
}

uint8_t X11Keyboard::borrow(int key)
{
    if (m_unused.isEmpty()) {
        return 0;
    }
    const uint8_t code = m_unused[m_nextUnused++ % m_unused.size()];
    m_borrowed.removeIf([code](const auto &borrowed) {
        return borrowed.value() == code;
    });
    const xcb_keysym_t names[] = {xcb_keysym_t(key), xcb_keysym_t(key)};
    xcb_change_keyboard_mapping(m_connection, 1, code, 2, names);
    m_borrowed.insert(key, code);
    return code;
}

void X11Keyboard::giveBack()
{
    for (const uint8_t code : std::as_const(m_borrowed)) {
        const xcb_keysym_t nothing = XCB_NO_SYMBOL;
        xcb_change_keyboard_mapping(m_connection, 1, code, 1, &nothing);
    }
    m_borrowed.clear();
    xcb_flush(m_connection);
}

void X11Keyboard::fake(uint8_t code, bool pressed)
{
    xcb_test_fake_input(m_connection, pressed ? XCB_KEY_PRESS : XCB_KEY_RELEASE, code, XCB_CURRENT_TIME, XCB_NONE, 0, 0, 0);
}

void X11Keyboard::next()
{
    if (!isConnected()) {
        m_queue.clear();
        return;
    }
    if (m_borrowed.isEmpty()) {
        loadLayout(); // it may have changed since the last time
    }
    while (!m_queue.isEmpty()) {
        const Event event = m_queue.first();
        if (event.pressed) {
            Place place = find(event.key);
            if (place.code == 0) {
                place.code = m_borrowed.value(event.key);
            }
            if (place.code == 0 && borrow(event.key) != 0) {
                xcb_flush(m_connection);
                m_wait.start();
                break; // and goes on with the same event
            }
            if (place.code != 0) {
                place.modifiers.removeIf([this](uint8_t modifier) {
                    return std::ranges::any_of(std::as_const(m_held), [modifier](const Place &held) {
                        return held.code == modifier;
                    });
                });
                for (const uint8_t modifier : std::as_const(place.modifiers)) {
                    fake(modifier, true);
                }
                fake(place.code, true);
                // The app looks at them when the key goes down.
                for (const uint8_t modifier : std::as_const(place.modifiers)) {
                    fake(modifier, false);
                }
                m_held.insert(event.key, place);
            }
        } else if (const Place place = m_held.take(event.key); place.code != 0) {
            fake(place.code, false);
        }
        m_queue.removeFirst();
    }
    xcb_flush(m_connection);
    if (!m_borrowed.isEmpty() && m_queue.isEmpty()) {
        m_giveBack.start();
    } else {
        m_giveBack.stop();
    }
}
