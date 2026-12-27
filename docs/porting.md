# Windows and macOS

Kachel starts on Windows and on Macs with Apple chips, but nobody has used it there with a real deck yet, so the files in the [releases](https://github.com/MineMax6543/kachel/releases) are for trying it. This page tells people who want to help how far the port is.

| Part | Linux | Windows | macOS |
|---|---|---|---|
| Core: profiles, plugin server, installer | ✅ | ✅ tests pass | ✅ tests pass on Apple chips |
| Reaching a deck by USB | ✅ | 🔨 written, never tried with a deck | 🔨 written, never tried with a deck |
| Window, simulated deck, Node.js and HTML plugins | ✅ | ✅ on GitHub's Windows, also from the installer | ✅ on GitHub's Mac, also from the disk image |
| Open files and websites, run commands, sounds, timers, multi-actions | ✅ | 🔨 builds, not tried | 🔨 built, not tried |
| Start at login | ✅ | 🔨 not tried | 🔨 not tried |
| Hotkeys, typing text, starting apps | ✅ | ✅ in tests | ✅ in tests |
| Volume, mixer and media keys | ✅ | 🔨 written, not tried | ✅ volume in tests; not for single apps |
| What is playing | ✅ | ❌ | ❌ |
| Profiles that follow the app, screensaver after a while | ✅ | 🔨 knows the app in tests | 🔨 written, not tried |
| Task manager and windows on the deck | ✅ | ❌ | ❌ |

What a system cannot do is missing from the list of actions there.

## Good to know

- macOS throws away the key presses of Kachel until you allow them in System Settings → Privacy & Security → Accessibility. It may ask again after an update, because the builds are not signed by a known developer.
- `Ctrl` in a hotkey is the command key on macOS, and `Meta` is the control key. A profile from another system does the same there.
- Windows does not pass on key presses to apps that run as administrator.

## How it is built

`KACHEL_LINUX_DESKTOP` decides whether everything that talks to Linux desktops is part of the app. It is on for Linux and off elsewhere. Turn it off on Linux to try the same code that Windows and macOS get:

```sh
cmake -B build-portable -DKACHEL_LINUX_DESKTOP=OFF
cmake --build build-portable
build-portable/bin/kachel --virtual-deck
```

- `src/portable/` has the C++ that replaces the Linux parts.
- `packaging/icons.py` makes the app icons for both systems from `data/kachel.svg`.
- `rust/src/system/` has one small file per system for USB, for plugin programs and for waking up the window.
- `packaging/craft/` tells KDE's build tool [Craft](https://develop.kde.org/docs/getting-started/building/craft/) how to build the app. It gets Qt and the KDE libraries ready-made.
- `.github/workflows/release.yml` does the same for a release, together with the packages for Linux.
- `.github/workflows/port.yml` builds, tests and starts the app on Windows and macOS for every push to `main` or `port` that changes the code. Installers and a picture of the window are attached to each run.

Plugins see `windows` or `mac` as their platform and get the program for that system from `CodePath`, `CodePathWin` or `CodePathMac`.
