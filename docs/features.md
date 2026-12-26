# What makes Kachel special

What you get here because Kachel is made for KDE Plasma. For the usual Stream Deck functions, see the [comparison](parity.md).

## Dynamic views

A dynamic view fills the whole deck with keys that change by themselves. The key at the top left leads back. Unlike a folder, there is nothing to set up or edit.

**Task Manager** is the first one:

- The top row shows the load of the processor, its temperature, memory, graphics card, disk and network.
- The other keys show the 24 busiest programs, sorted by processor or memory. All processes of an app count as one.
- Press a program to see more about it, or to quit it. If an app does not react, you can force it. Kachel itself and parts of the system cannot be quit here.

The view stays open when another app comes to the front.

## Part of your desktop

| Feature | What it does |
|---|---|
| **KDE Shortcut** | Does what any global shortcut of Plasma does, even if no keys are assigned to it |
| **Virtual Desktop** and **Activity** | Switch to them with a key |
| **Hotkey** and **Type Text** on Wayland | Work in any app, after you allow it once |
| **Now Playing** | Shows the cover and title from any media player that Plasma knows |
| **Volume** | For speakers, microphone, or a single app while it plays |
| **System Monitor** | Every sensor that Plasma offers, such as load, temperatures or network speed, with a graph of the last minute |
| **Profiles for apps** | The deck changes with the active window, and goes back afterwards |
| **Your colors** | The window follows your color scheme, and plugins get your accent color |

## On the deck

- **Key Logic:** different actions for press, double press and hold, with several steps each.
- **Timers keep running** on hidden pages, and notify you at the end.
- **Carousel, own brightness, last used page:** options for each profile.
- **Pages without a limit,** with keys to turn them added for you if you like. With the carousel, the last page can have a key that leads back to the first.
- **Screensaver** with your own picture, after some minutes or while the screen is locked. The keys of a locked computer then do nothing.
- **A picture for when Kachel is off** stays on the deck instead of its logo.

## Safe to try things

- **Undo and redo** for keys and pages, up to 100 steps.
- **Deleted profiles** can be restored, up to the last 20.
- **Imports never replace** a profile. They come in as copies, and Kachel lists what it could not take over.
- **A crashing plugin** takes nothing else down, and restarts by itself.

## Open

- **Plugins without a store:** install them from any file. No account is needed.
- **Linux programs as plugins,** besides Node.js and HTML.
- **Plain files:** profiles are JSON, and the [formats are documented](profile-format.md).
- **Free software** under GPL-3.0-or-later.
