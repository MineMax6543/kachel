# Kachel: a native KDE Plasma app for Stream Deck

"Kachel" (German for "tile") is a working name. It avoids Elgato's trademarks and is easy to change before step 1.

## Context

You want a native Stream Deck app for CachyOS / KDE Plasma that runs existing Stream Deck plugins. OpenDeck 2.14.3 is installed and does part of this, but its interface is a web view. You chose:

- a new native app, not a fork of OpenDeck
- unencrypted plugins only
- Node.js, HTML and Linux plugins first, Wine later
- all four KDE feature groups in v1: per-app profiles, media and audio, desktop control, system monitoring

**Your machine:** Stream Deck XL (`0fd9:006c`, 32 keys, currently `/dev/hidraw11`), Plasma 6.8.4 on Wayland, Qt 6.12, KF 6.33, PipeWire, Node 26.15.

**Main limit:** Elgato encrypts many current Marketplace plugins. Those can't run here, and we won't bypass the encryption. The app will recognise them and say why they can't be installed.

> **Changed since:** the core was later rewritten in Rust and lives in `rust/`; the C++ folders `device`, `core`, `import` and `pluginhost` only wrap it. Reading `.streamDeckProfile` files, multi-actions and `ApplicationsToMonitor` were added. The README describes the code as it is now.

## Approach

**Stack:** C++20, Qt 6, Kirigami, CMake. All needed libraries are installed; only the build package `extra-cmake-modules` is missing. Rust is not set up here and would add a binding layer for little gain.
**Licence:** GPL-3.0-or-later, which also permits reusing OpenDeck code with attribution.
**Location:** `/home/max/Desktop/Projekte/kachel/`, its own git repo, with a copy of `.claude/settings.json`.

One process lives in the tray. The window and WebEngine load only when needed.

| Folder | Responsibility |
|---|---|
| `src/device/` | Device interface, XL backend over hidraw, fake device for tests |
| `src/core/` | Profiles, pages, folders, action instances, saving, key rendering |
| `src/pluginhost/` | WebSocket server, process launch, manifest parsing, installer |
| `src/actions/` | Built-in actions, using the same internal interface as plugins |
| `src/kde/` | KWin, MPRIS, audio, sensors, shortcuts |
| `src/ui/` | Kirigami editor, plugin settings view, tray |
| `packaging/` | PKGBUILD, udev rule, desktop file, autostart |
| `tests/`, `docs/` | Automated tests, protocol notes |

### Design decisions

- **Device:** HID I/O runs on its own thread. Each key keeps only its newest pending image, because plugins can send images very fast.
- **Data model:** device → profile → page/folder → key → action instance. Each instance has an opaque context ID, settings, state, and title/image overrides per state. Saved as JSON in `~/.config/kachel/`, written atomically.
- **Plugins:** stored in `~/.local/share/kachel/plugins/`, each with its own log file. A crashed plugin restarts with increasing delays and never takes the app down.
- **Plugin SVGs:** rendered with librsvg, because QtSvg supports only a subset of SVG.
- **Local server:** listens on 127.0.0.1 only and accepts only the plugin and settings-page IDs it issued.
- **Plugin trust:** plugins run with your user rights, as in Elgato's app. The installer says so before installing.

### KDE integration

| Feature | Mechanism |
|---|---|
| Per-app profiles | KWin script reporting the active window over D-Bus, reloaded if KWin restarts |
| Media | MPRIS over D-Bus, including cover art |
| Audio | PulseAudioQt: volume and mute per app and device |
| Launch apps | KService / KIO |
| Hotkeys | RemoteDesktop portal with libei, permission remembered |
| KDE shortcuts | KGlobalAccel over D-Bus |
| Virtual desktops, activities | KWin and ActivityManager over D-Bus |
| System values | `org.kde.ksystemstats1` over D-Bus |

## Steps

**0. Setup.** You install `extra-cmake-modules` with `sudo pacman -S extra-cmake-modules`. Create the repo and CMake skeleton. Move the appendix below to `docs/protocol.md`.

**1. Three small experiments.** These test the riskiest assumptions before anything is built on them:
- Show an image on each XL key and read presses. Confirm which index is which key.
- Run Elgato's `hello-world` or `counter` sample from start to a key press that changes the key.
- Open one real plugin settings page in a Kirigami window and save a setting. Compare `file://` with a localhost server.

*If one fails, stop and revise the plan.*

**2. Core and editor.** Profiles, pages, folders, saving. Editor with an 8×4 grid, action list, drag and drop, title and icon editing, brightness, tray icon. Reconnects after unplugging and after suspend.

**3. Plugin host.** Full event and command set from the appendix for keys, settings pages, global settings, and install/remove of `.streamDeckPlugin` files. The installer:
- refuses encrypted plugins (manifest starts with `ELGATO`)
- refuses `.exe`-only plugins, noting that Wine support is planned
- warns about bundled Windows/macOS `.node` addons or helper programs

**4. KDE features,** in this order: per-app profiles, desktop control, media and audio, system monitoring.

**5. Packaging.** PKGBUILD, autostart, and our own udev rule numbered below 73. The current rule belongs to the `opendeck` package, so removing OpenDeck would otherwise remove access to the deck.

**Later, not in v1:** Wine plugins, multi-actions, dials/touch strip/infobar, other Stream Deck models (untested without hardware), importing `.streamDeckProfile` files, `ApplicationsToMonitor`, a plugin store.

## Known traps

- **Node version:** manifests may ask for 20, 24 or 26. Use the system's Node 26 and show a warning on mismatch.
- **Working directory:** start plugins in their own folder. Check whether the Node SDK depends on this for its manifest and logs.
- **Platform value:** `-info` only documents `mac` and `windows`. Check what OpenDeck sends for native plugins, then test against real ones.
- **Settings-page ID:** use the action's context ID, since pages may send their own ID as `context`.
- **Settings echo:** when one side saves settings, send `didReceiveSettings` only to the other side.
- **Start order:** hold events until the plugin has registered.
- **Image paths:** manifest images have no file extension and may have `@2x` versions.
- **Two apps, one deck:** if OpenDeck is running, show a message and don't open the device.

## Verification

- **Automated (`ctest`):** HID packets byte for byte, manifest parsing (including encrypted, broken and `.exe` cases), save/load, and the protocol using a scripted WebSocket client with the fake device.
- **Real plugins:**
  - Node: `hello-world` and `counter` from `elgatosf/streamdeck-plugin-samples`. `hello-world` has a prebuilt file in the repo; `counter` is still to be checked.
  - HTML: Home Assistant from the GitHub releases of `cgiesche/streamdeck-homeassistant`. First confirm that the release has a readable manifest. Full testing needs a Home Assistant server; without one, test loading and the settings page.
- **On your XL:**
  - all 32 keys show the right image and respond
  - unplug/replug and suspend/resume both recover
  - switching between two apps changes the profile
  - a hotkey reaches a Wayland window
  - media and volume keys work
  - CPU, GPU, RAM and temperature values update
- **Package:** installs, starts at login, and still reaches the deck with OpenDeck removed.

---
