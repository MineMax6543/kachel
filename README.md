# Kachel

A native KDE Plasma app for the Elgato Stream Deck XL that runs existing Stream Deck plugins. "Kachel" is a working name.

## Features

- Editor with profiles, pages, folders, drag and drop, own titles and pictures
- Stream Deck plugins written for Node.js, as HTML pages or as Linux programs
- Profiles that change with the active app
- Imports `.streamDeckProfile` files, see [docs/profile-format.md](docs/profile-format.md)
- Actions for apps, files, websites, commands, hotkeys, text, KDE shortcuts, virtual desktops and activities
- Media control, covers, and volume per device and app
- System values such as load, temperatures and network speed, with a graph

Not supported yet: plugins for Windows through Wine, multi-actions, dials, and other Stream Deck models. See [docs/plan.md](docs/plan.md).

## Install

On Arch Linux and CachyOS:

```sh
cd packaging
makepkg -si
```

This also gives you access to the deck, opens plugin and profile files with Kachel, and handles `streamdeck://` addresses. "Start at Login" is in the menu next to the profiles.

## Build and run

Needs Qt 6, KDE Frameworks 6, CMake, Ninja and the packages listed in [packaging/PKGBUILD](packaging/PKGBUILD).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
./build/src/kachel
```

Only one program can use the deck at a time, so quit OpenDeck first. Without a deck, `--virtual-deck` shows a simulated one. `--background` starts in the system tray only.

## Test

```sh
ctest --test-dir build -j12 --output-on-failure
```

The tests use a simulated deck, their own settings folder, their own D-Bus and a sound server without sound cards, so they do not touch the running desktop. `KACHEL_SHOTS=<folder>` saves pictures of the window.

## Files

| Folder | Content |
|---|---|
| `~/.config/kachel/decks/` | Profiles |
| `~/.config/kachel/plugins/` | Settings of plugins, which may include passwords |
| `~/.local/share/kachel/plugins/` | Installed plugins |
| `~/.local/state/kachel/logs/` | One log per plugin |
| `~/.local/state/kachel/keyboard-permission` | Remembers that Kachel may press keys |

`QT_LOGGING_RULES='kachel.*.debug=true'` shows key presses and more in the terminal.

## Plugins

Plugins written for Node.js, as HTML pages or as Linux programs work. Plugins that Elgato encrypted and plugins that only contain a Windows or macOS program cannot be installed.

Licence: GPL-3.0-or-later
