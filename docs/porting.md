# Windows and macOS

Kachel does not run on Windows or macOS yet. This page tells people who want to help how far the port is.

| Part | Linux | Windows | macOS |
|---|---|---|---|
| Core: profiles, plugin server, installer | ✅ | ✅ tests pass | ✅ tests pass on Apple chips |
| Reaching a deck by USB | ✅ | 🔨 written, never tried with a deck | 🔨 written, never tried with a deck |
| Window, simulated deck, Node.js and HTML plugins | ✅ | 🔨 not built yet | 🔨 built, plugins work in tests, the window does not load yet |
| Open files and websites, run commands, sounds, timers, multi-actions | ✅ | 🔨 not built yet | 🔨 built, not tried |
| Start at login | ✅ | 🔨 not tried | 🔨 not tried |
| Hotkeys, typing text, starting apps, volume, media | ✅ | ❌ | ❌ |
| Profiles that follow the app, screensaver after a while | ✅ | ❌ | ❌ |
| Task manager, mixer and windows on the deck | ✅ | ❌ | ❌ |

What a system cannot do is missing from the list of actions there.

## How it is built

`KACHEL_LINUX_DESKTOP` decides whether everything that talks to Linux desktops is part of the app. It is on for Linux and off elsewhere. Turn it off on Linux to try the same code that Windows and macOS get:

```sh
cmake -B build-portable -DKACHEL_LINUX_DESKTOP=OFF
cmake --build build-portable
build-portable/bin/kachel --virtual-deck
```

- `src/portable/` has the C++ that replaces the Linux parts.
- `rust/src/system/` has one small file per system for USB, for plugin programs and for waking up the window.
- `packaging/craft/` tells KDE's build tool [Craft](https://develop.kde.org/docs/getting-started/building/craft/) how to build the app. It gets Qt and the KDE libraries ready-made.
- `.github/workflows/port.yml` builds, tests and starts the app on Windows and macOS for every push to `main` or `port` that changes the code. Installers and a picture of the window are attached to each run.

Plugins see `windows` or `mac` as their platform and get the program for that system from `CodePath`, `CodePathWin` or `CodePathMac`.
