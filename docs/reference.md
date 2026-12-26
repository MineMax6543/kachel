# Reference

Everything the [README](../README.md) leaves out.

## Multi-actions and key logic

| Action | What it does |
|---|---|
| Multi-Action | Does its steps in order. Pressing the key again does nothing until they are done. |
| Multi-Action Switch | Has two lists of steps and alternates between them |
| Random Action | Does one of its steps |
| Key Logic | Has a list each for press, double press (within 300 ms) and hold (500 ms) |
| Dial Actions | Only for dials. Has a list each for turning left, turning right, pressing and touching |

Folders and other multi-actions cannot be steps.

## Decks

| `--model` | Deck | Tested |
|---|---|---|
| `xl` | Stream Deck XL | On the device |
| `mk2`, `original`, `mini` | Stream Deck MK.2 and Scissor Keys, the first Stream Deck, Mini | Only simulated |
| `plus`, `plus-xl` | Stream Deck + and + XL | Only simulated |
| `neo` | Stream Deck Neo. The two points beside the bar turn the page | Only simulated |
| `pedal` | Stream Deck Pedal | Only simulated |

On a deck with dials, drag an action onto the strip above a dial. Actions that do not work there are refused. **Volume**, **Brightness** and **Now Playing** react to turning; for anything else, use **Dial Actions**. Swiping over the strip turns the page.

## Deck on the screen

**Show Deck on Screen** in the tray menu, or `kachel --screen-deck`, shows the connected deck above all windows. Keys stay pressed for as long as you hold the mouse button. Drag the empty space to move it, and use the wheel on dials. It needs Wayland.

## Task Manager

| Press | What happens |
|---|---|
| **Task Manager** | Opens the view. The load is updated every second, the programs every two seconds. |
| **Sort by** | Changes between processor and memory |
| **CPU**, **Memory**, **GPU**, **Disk** or **Network** | Opens the page of that part, see below |
| A program | Shows its processor load, memory, number of processes and disk use, and what it takes of the graphics card once the **GPU** page was open |
| **Quit app** | Tells the app to end. **Force to quit** then appears in case it does not react. |
| The key at the top left | Leads back |

| Page | What it shows |
|---|---|
| **CPU** | Load, temperature and clock, and the load of every core |
| **Memory** | What is used, by programs, as cache, free and swapped, and the programs that use most |
| **GPU** | For every graphics card: load, memory (VRAM), temperature, power and clocks. Then the programs that use most of its memory; a brighter green means more load. They take a few seconds to appear. |
| **Disk** | Read and write speed, how full each mounted volume is (red above 90%), every drive with its speed, and the programs that read and write most |
| **Network** | Speed, amount of data since the start of the computer, and every network device |

- Drives show their temperature if they are NVMe drives, and their size otherwise.
- The disk use of programs that run as another user, such as system services, is not known. It is shown as 0 or left out.
- What Plasma cannot measure on a graphics card is left out.

- Only apps can be quit, including helpers that start with Plasma. Parts of the system and Kachel itself are shown without that key.
- All processes of an app end together. For a terminal, that includes what runs inside it.
- Save your work first. Many apps end without asking about unsaved changes, and a forced app never asks.
- The view shows as many programs as fit on the deck, 24 on a Stream Deck XL.
- To open it without the deck, right-click the key in the window and choose **Show on Deck**.

## Undo

`Ctrl+Z` takes back up to 100 changes to keys and pages since the start of Kachel. Settings, such as the name and options of a profile, stay as they are. It also leaves out what plugins save themselves, including changes made in their settings pages.

## Plugins

Plugins written for Node.js, as HTML pages or as Linux programs work. Plugins that Elgato encrypted and plugins that only contain a Windows or macOS program cannot be installed.

- **Trust:** plugins run with your rights and can do whatever you can. Install only those you trust.
- **Crashes:** a crashed plugin restarts after 1, 3, 10, 30 and 60 seconds, then stays off until you restart it in the settings.
- **Multi-actions:** actions of plugins work as steps unless the plugin rules it out.
- **Apps:** plugins that ask for it are told when an app starts or quits. The name has to be the one of the Linux program; an `.exe` at the end is ignored.

[plugins.md](plugins.md) explains how to write one.

## Files

| Folder | Content |
|---|---|
| `~/.config/kachel/decks/` | Profiles, and in `deck.json` the brightness, screensaver and exit picture of a deck |
| `~/.config/kachel/decks/*/deleted/` | The last 20 deleted profiles |
| `~/.config/kachel/images/` | Copies of the pictures you chose |
| `~/.config/kachel/plugins/` | Settings of plugins, which may include passwords |
| `~/.local/share/kachel/plugins/` | Installed plugins |
| `~/.local/share/kachel/iconpacks/` | Icon packs you added |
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
| `--model <model>` | Which one to simulate, see [Decks](#decks). `xl` if missing |
| `--screen-deck` | Shows the deck above all windows, or hides it |

A plugin, profile or icon pack file or a `streamdeck://` address can follow. The package opens these with Kachel by itself.

## Source code

| Folder | Content |
|---|---|
| `rust/` | The core in Rust: talks to the deck, keeps profiles, runs plugins and their WebSocket server, reads plugin packages and Elgato profiles |
| `src/bridge/` | Connects the core to the C++ code. [rust/src/bridge.rs](../rust/src/bridge.rs) lists everything the two exchange |
| `src/device/`, `src/core/`, `src/import/`, `src/pluginhost/` | Thin C++ classes around the core, and the drawing of keys |
| `src/kde/`, `src/actions/` | The built-in actions, which use Plasma's own C++ libraries |
| `src/ui/`, `src/app/` | The window, made with Qt Quick and Kirigami |

C++ calls the core, never the other way round. The core answers with a list of things to do, such as drawing a key.

`tools/tabler-icons.py` updates the icons in `data/icons/` and the pack in `data/iconpacks/`.

## Test

```sh
ctest --test-dir build -j12 --output-on-failure
```

CTest runs the tests of the core, too. The tests use a simulated deck, their own settings folder, their own D-Bus and a sound server without sound cards, so they do not touch the running desktop. `KACHEL_SHOTS=<folder>` saves pictures of the window.

## More

- [profile-format.md](profile-format.md): Elgato's profile files, what is imported, and Kachel's own `.kachelProfile` files
- [icon-packs.md](icon-packs.md): what icon packs look like
- [protocol.md](protocol.md): the protocols of the deck and of plugins
- [plan.md](plan.md): the original plan

Kachel is under [GPL-3.0-or-later](../LICENSE). The icons are from [Tabler Icons](https://tabler.io/icons) and have the MIT license.
