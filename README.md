<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
    <img alt="Kachel" src="docs/images/logo.svg" width="360">
  </picture>
</p>

<p align="center">
  Use your Stream Deck on Linux, with the plugins you know.<br>
  <img alt="Linux" src="https://img.shields.io/badge/Linux-Wayland_and_X11-3daee9">
  <a href="LICENSE"><img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-f67400"></a>
</p>

---

![How Kachel works](docs/images/overview.svg)

- **Native:** no browser window, but a real Linux app that is light or dark like your desktop and
  knows your apps, windows, media players and sound devices. At home on KDE Plasma, and it also runs on
  GNOME and X11 desktops.
- **Runs Stream Deck plugins:** those written for Node.js, as HTML pages or as Linux programs.
- **Familiar:** drag actions onto keys, and bring your `.streamDeckProfile` files with you.

## Install

1. Get the file for your system from the [releases](https://github.com/MineMax6543/kachel/releases). There are packages for
   Arch Linux and CachyOS, Debian, Ubuntu, Linux Mint, Fedora and openSUSE.
2. [Install it](docs/distributions.md#install).
3. Start **Kachel** from the application menu.

**On Windows and macOS,** Kachel is new: it starts, but nobody has tried it there with a real deck yet.
The files are in the same place. [How far it is](docs/porting.md)

**On GNOME,** log out and in again, then press **Settings → General → Turn On the GNOME Extension**.
Without it, everything works except what needs to know your windows.
[What works where](docs/distributions.md)

## Connect

| | |
|---|---|
| **The deck** | Plug it in; it appears by itself. Quit other Stream Deck apps such as OpenDeck first, because only one can use the deck at a time. |
| **Plugins** | Drop a `.kachelPlugin` or `.streamDeckPlugin` file onto the window, or use **Settings → Plugins → Install from File…** |
| **Your old profiles** | **Settings → Profiles → Import Profiles or Backup…** Kachel tells you what it could not take over. |
| **Every day** | Turn on **Settings → General → Start at login**. Kachel then waits in the system tray, or in the background where there is none, as on GNOME. |

## What you get

| | |
|---|---|
| 🗂️ **Profiles** | pages, folders, switching with the active app, a default profile, export, backup, restoring deleted ones |
| ⛓️ **Multi-actions** | several steps with one key, switching between two sets, a random one, delays |
| 👆 **Key logic** | different actions for press, double press and hold |
| 🖥️ **Desktop** | apps, files, websites, commands, hotkeys, text, KDE shortcuts, virtual desktops, activities |
| 🎵 **Media and sound** | play, pause, skip, covers, volume and mute for each device and app, sound files |
| 📈 **System** | load, temperatures, network speed and other sensors, with a graph |
| 🗃️ **Deck apps** | fill the whole deck: a task manager for programs, processor, graphics card, drives and network, a mixer for all apps with sound, and all open windows |
| ⏲️ **Timer** | counts down on the key and notifies you at the end |
| 🖱️ **Deck on the screen** | your keys above all windows, for the mouse |
| 🎨 **Look** | almost 6,000 icons, icon packs, own titles and pictures, animated ones too, one picture behind all keys, a screensaver, a picture for when Kachel is not running |
| ↩️ **Editor** | drag and drop, copy and paste, undo and redo |

Encrypted plugins and plugins that are only made for Windows or macOS do not work.

> [!NOTE]
> Only the **Stream Deck XL** was tested on the device. Support for the Stream Deck, MK.2, Mini, +,
> \+ XL, Neo and Pedal is built from Elgato's documentation. If you have one of these, please
> [tell us how it went](https://github.com/MineMax6543/kachel/issues).

## Examples

**Start work with one key:** drag **Multi-Action** onto a key and give it these steps.

1. **Virtual Desktop:** your work desktop
2. **Start App:** your mail program
3. **Add Delay:** 1000 ms
4. **Open Website:** your calendar

**One key for your music:** drag **Key Logic** onto a key.

| Press | Double Press | Hold |
|---|---|---|
| **Media Control:** play or pause | **Media Control:** next track | **Volume:** mute or unmute |

## Staying connected

![Staying connected](docs/images/staying-connected.svg)

Kachel also redraws all keys after your computer wakes up. A plugin that keeps crashing stays off
until you press **Restart Plugin** in **Settings → Plugins**.

## Something wrong?

**The deck does not show up:** unplug it and plug it in again, so that the access rule from the
installation takes effect.

**A plugin does not work:** open **Settings → Plugins → Show Log** and add what it says to an
[issue](https://github.com/MineMax6543/kachel/issues). Look through it first: plugins may write
personal data into their logs.

---

**[What makes Kachel special](docs/features.md)** ·
**[Comparison with Elgato's app](docs/parity.md)** ·
**[Roadmap](docs/roadmap.md)** ·
**[Writing plugins](docs/plugins.md)** ·
**[Deck App standard](docs/deck-apps.md)** ·
**[Distributions and desktops](docs/distributions.md)** ·
**[Building and reference](docs/reference.md)** ·
**[Website](https://minemax6543.github.io/kachel/)**

<sub>Not affiliated with Elgato. Stream Deck is a trademark of Corsair Memory, Inc. Icons by
[Tabler Icons](https://tabler.io/icons), MIT license.</sub>
