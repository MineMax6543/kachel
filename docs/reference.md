# Reference

Everything the [README](../README.md) leaves out.

## Multi-actions and key logic

| Action | What it does |
|---|---|
| Multi-Action | Does its steps in order. Pressing the key again does nothing until they are done. |
| Multi-Action Switch | Has two lists of steps and alternates between them |
| Random Action | Does one of its steps |
| Key Logic | Has a list each for press, double press (within 300 ms) and hold (500 ms) |

Folders and other multi-actions cannot be steps.

## Undo

`Ctrl+Z` takes back up to 100 changes to keys, pages and profile options since the start of Kachel. It leaves out what plugins save themselves, including changes made in their settings pages.

## Plugins

Plugins written for Node.js, as HTML pages or as Linux programs work. Plugins that Elgato encrypted and plugins that only contain a Windows or macOS program cannot be installed.

- **Trust:** plugins run with your rights and can do whatever you can. Install only those you trust.
- **Crashes:** a crashed plugin restarts after 1, 3, 10, 30 and 60 seconds, then stays off until you restart it in the settings.
- **Multi-actions:** actions of plugins work as steps unless the plugin rules it out.
- **Apps:** plugins that ask for it are told when an app starts or quits. The name has to be the one of the Linux program; an `.exe` at the end is ignored.

[protocol.md](protocol.md) describes how the app and plugins talk to each other.

## Files

| Folder | Content |
|---|---|
| `~/.config/kachel/decks/` | Profiles, and in `deck.json` the brightness, screensaver and exit picture of a deck |
| `~/.config/kachel/decks/*/deleted/` | The last 20 deleted profiles |
| `~/.config/kachel/images/` | Copies of the pictures you chose |
| `~/.config/kachel/plugins/` | Settings of plugins, which may include passwords |
| `~/.local/share/kachel/plugins/` | Installed plugins |
| `~/.local/state/kachel/logs/` | One log per plugin |
| `~/.local/state/kachel/keyboard-permission` | Remembers that Kachel may press keys |

`QT_LOGGING_RULES='kachel.*.debug=true'` shows key presses and more in the terminal.

## Build and run

Needs Rust, Qt 6, KDE Frameworks 6, CMake, Ninja and the packages listed in [packaging/PKGBUILD](../packaging/PKGBUILD).

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
./build/src/kachel
```

Only one program can use the deck at a time, so quit OpenDeck first.

## Command line

| Option | Meaning |
|---|---|
| `--background` | Starts in the system tray without a window |
| `--virtual-deck` | Shows a simulated deck instead of a real one |

A plugin file, a profile file or a `streamdeck://` address can follow. The package opens these with Kachel by itself.

## Source code

| Folder | Content |
|---|---|
| `rust/` | The core in Rust: talks to the deck, keeps profiles, runs plugins and their WebSocket server, reads plugin packages and Elgato profiles |
| `src/bridge/` | Connects the core to the C++ code. [rust/src/bridge.rs](../rust/src/bridge.rs) lists everything the two exchange |
| `src/device/`, `src/core/`, `src/import/`, `src/pluginhost/` | Thin C++ classes around the core, and the drawing of keys |
| `src/kde/`, `src/actions/` | The built-in actions, which use Plasma's own C++ libraries |
| `src/ui/`, `src/app/` | The window, made with Qt Quick and Kirigami |

C++ calls the core, never the other way round. The core answers with a list of things to do, such as drawing a key.

`tools/tabler-icons.py` updates the icons in `data/icons/`.

## Test

```sh
ctest --test-dir build -j12 --output-on-failure
```

CTest runs the tests of the core, too. The tests use a simulated deck, their own settings folder, their own D-Bus and a sound server without sound cards, so they do not touch the running desktop. `KACHEL_SHOTS=<folder>` saves pictures of the window.

## More

- [profile-format.md](profile-format.md): Elgato's profile files, what is imported, and Kachel's own `.kachelProfile` files
- [protocol.md](protocol.md): the protocols of the deck and of plugins
- [plan.md](plan.md): the original plan

Kachel is under [GPL-3.0-or-later](../LICENSE). The icons are from [Tabler Icons](https://tabler.io/icons) and have the MIT license.
