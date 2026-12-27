# Reference

Everything the [README](https://github.com/MineMax6543/kachel#readme) leaves out.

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

**Show Deck on Screen** in the tray menu, or `kachel --screen-deck`, works in Plasma and on X11. It shows the connected deck above all windows. Keys stay pressed for as long as you hold the mouse button. Drag the empty space to move it, and use the wheel on dials. It needs Wayland.

## Mixer

| Key | What happens |
|---|---|
| The one with the level | Mutes, or turns the sound on again |
| **+** and **−** | 5% louder or quieter, and on while you hold them. Louder stops at 100% and also turns the sound on again. |
| Loudspeaker, on decks with four rows | Mutes as well |

- Each app has a column. More than fit are below: scroll down with the [navigation](#navigation) keys.
- An app is listed from the first sound it plays while the mixer is open. It then stays until you close the mixer.

## Windows

- Lists what the taskbar would show, in the order in which the windows were opened.
- With several virtual desktops, a window tells on which one it is. Pressing it takes you there.
- Windows cannot be closed here, so that no work is lost by accident.

## Navigation

| Key of the column | What it does |
|---|---|
| Top | Leads back, and out of the app in the end |
| Second from the bottom | Scrolls up |
| Bottom | Scrolls down |

- The others stay empty, which is the second one from the top on an XL. The keys for scrolling only appear if there is more than fits, and are dim at the end.
- **Settings → Deck → Navigation** puts the column at the left or right, for each deck on its own. The keys that lead out of folders move to the same side and change places with the key that was there. One that you put somewhere else stays.
- The keys that turn the pages of a profile stay in the lower corners.

## When a key acts

Keys do what they do when you **release** them. Some have to know how long you hold them:

| Action | While you hold it |
|---|---|
| Hotkey, Hotkey Switch | Keeps the key combination pressed, for example for push to talk |
| Volume, and **+** and **−** in the mixer | Go on after half a second. A short press changes the volume once, on release. |
| Timer | Starts over after 0.7 seconds. A short press starts or pauses it, on release. |
| Key Logic | Does the steps for holding after half a second |
| Actions of plugins | Hear about the press at once, as plugins expect. What they do then is up to them. |

Dials act as soon as you press them. If another page or profile appears while you hold a key, it does nothing.

## Task Manager

| Press | What happens |
|---|---|
| **Task Manager** | Opens the view. The load is updated every second, the programs every two seconds. |
| **Sort by** | Changes between processor and memory |
| **CPU**, **Memory**, **GPU**, **Disk** or **Network** | Opens the page of that part, see below |
| A program | Shows its processor load, memory, number of processes and disk use, and what it takes of the graphics card once the **GPU** page was open |
| **Quit app** | Tells the app to end. **Force to quit** then appears in case it does not react. |
| The column at the edge | Leads back and scrolls, see [navigation](#navigation) |

| Page | What it shows |
|---|---|
| **CPU** | Load, temperature and clock, and the load of every core |
| **Memory** | What is used, by programs, as cache, free and swapped, and the programs that use most |
| **GPU** | For every graphics card: load, memory (VRAM), temperature, power and clocks. Then the programs that use most of its memory; a brighter green means more load. They take a few seconds to appear. |
| **Disk** | Read and write speed, how full each mounted volume is (red above 90%), every drive with its speed, and the programs that read and write most |
| **Network** | Speed, amount of data since the start of the computer, and every network device |

- Drives show their temperature if they are NVMe drives, and their size otherwise.
- The disk use of programs that run as another user, such as system services, is not known. It is shown as 0 or left out.
- What Plasma's measuring service cannot see on a graphics card is left out.

- Only apps can be quit, including helpers that start with Plasma. Parts of the system and Kachel itself are shown without that key.
- All processes of an app end together. For a terminal, that includes what runs inside it.
- Save your work first. Many apps end without asking about unsaved changes, and a forced app never asks.
- The first page shows 21 programs at a time on an XL, and 24 on a + XL. Scroll for more.
- The graphs over whole rows of an XL or + XL show the last two minutes, those on single keys the last one. Those of a program show two minutes everywhere and already know what it did before you opened its page.
- If a processor has many cores, up to four share a key on an XL or + XL, so that all fit on one page.
- Needs a deck with at least 5 × 3 keys, as all [deck apps](features.md#deck-apps) do.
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

To install it, [make a package](distributions.md#install). To work on it, build it in its folder. Needs Rust, Qt 6.8, KDE Frameworks 6, CMake, Ninja and the packages listed in [packaging/PKGBUILD](https://github.com/MineMax6543/kachel/blob/main/packaging/PKGBUILD).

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
| `src/bridge/` | Connects the core to the C++ code. [rust/src/bridge.rs](https://github.com/MineMax6543/kachel/blob/main/rust/src/bridge.rs) lists everything the two exchange |
| `src/device/`, `src/core/`, `src/import/`, `src/pluginhost/` | Thin C++ classes around the core, and the drawing of keys |
| `src/kde/`, `src/actions/` | The built-in actions, which use KDE's C++ libraries, X11 and an extension for GNOME in `data/gnome-shell/` |
| `src/ui/`, `src/app/` | The window, made with Qt Quick and Kirigami |

C++ calls the core, never the other way round. The core answers with a list of things to do, such as drawing a key.

`tools/tabler-icons.py` updates the icons in `data/icons/` and the pack in `data/iconpacks/`.

## Test

```sh
ctest --test-dir build -j12 --output-on-failure
```

CTest runs the tests of the core, too. The tests use a simulated deck, their own settings folder, their own D-Bus and a sound server without sound cards, so they do not touch the running desktop. `KACHEL_SHOTS=<folder>` saves pictures of the window.

## Website

The pages in `docs/` are also a [website](https://minemax6543.github.io/kachel/), made with [mdBook](https://rust-lang.github.io/mdBook/). GitHub builds it from `main` whenever they change.

- **Look at it on your computer:** `mdbook serve` in the folder of the source code.
- **New pages** have to be listed in `docs/SUMMARY.md`.
- **Links to files outside of `docs/`** need the full address on GitHub, or they do not work on the website.

## More

- [deck-apps.md](deck-apps.md): the standard for deck apps
- [profile-format.md](profile-format.md): Elgato's profile files, what is imported, and Kachel's own `.kachelProfile` files
- [icon-packs.md](icon-packs.md): what icon packs look like
- [protocol.md](protocol.md): the protocols of the deck and of plugins
- [plan.md](plan.md): the original plan

Kachel is under [GPL-3.0-or-later](https://github.com/MineMax6543/kachel/blob/main/LICENSE). The icons are from [Tabler Icons](https://tabler.io/icons) and have the MIT license.
