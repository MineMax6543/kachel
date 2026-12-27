# Distributions and desktops

## Install

Get the file for your system from the [releases](https://github.com/MineMax6543/kachel/releases) and open a terminal where it is:

| System | Command |
|---|---|
| Arch Linux, CachyOS, Manjaro | `sudo pacman -U ./kachel-*-arch-x86_64.pkg.tar.zst` |
| Debian 13, Ubuntu 26.04, Ubuntu 24.04, Linux Mint 22 | `sudo apt install ./kachel-*.deb` |
| Fedora 44 | `sudo dnf install ./kachel-*.rpm` |
| openSUSE Tumbleweed | `sudo zypper install --allow-unsigned-rpm ./kachel-*.rpm` |

## Make the package yourself

`sudo packaging/dependencies.sh` installs what is needed for it on Debian, Ubuntu, Fedora and openSUSE. Then one command makes the package for your system:

| System | Command | Then install |
|---|---|---|
| Arch Linux, CachyOS, Manjaro | `cd packaging && makepkg -si` | done by the command |
| Debian 13, Ubuntu 26.04 | `packaging/build.sh` | `sudo apt install ./build-package/kachel_*.deb` |
| Fedora 44 | `packaging/build.sh` | `sudo dnf install ./build-package/kachel-*.rpm` |
| openSUSE Tumbleweed | `packaging/build.sh` | `sudo zypper install --allow-unsigned-rpm ./build-package/kachel-*.rpm` |
| Ubuntu 24.04 and systems based on it, such as Linux Mint 22 | `packaging/bundle.py`, **on Debian 13** | `sudo apt install ./kachel_*ubuntu24.04_amd64.deb` |

Ubuntu 24.04 has a Qt and a Node.js that are too old. Its package brings both along, which makes it about 200 MB in size.

`.github/workflows/release.yml` does all of this for the releases, and tries each package on a fresh system.

Debian 12, Ubuntu 22.04 and older are not supported.

## What works where

| | Plasma | GNOME on Wayland | X11 desktops | Other Wayland desktops |
|---|---|---|---|---|
| Keys, plugins, media, sound, system values, task manager | ✅ | ✅ | ✅ | ✅ |
| Profiles for apps, **Windows**, **Virtual Desktop** | ✅ | ✅ with the extension | ✅ | ❌ |
| **Hotkey** and **Type Text** | ✅ after you allow it once | ✅ after you allow it once | ✅ | only if its portal can control the keyboard |
| Deck on the screen | ✅ | ❌ | ✅ | ✅ if it has layer shell |
| **KDE Shortcut**, **Activity** | ✅ | ❌ | ❌ | ❌ |
| Tray icon | ✅ | with an extension such as AppIndicator | ✅ | depends on the panel |

Kachel hides actions that your desktop cannot do.

## GNOME

GNOME does not tell apps about each other's windows. Kachel comes with a small extension that does:

1. Log out and in again after installing Kachel.
2. Press **Settings → General → Turn On the GNOME Extension**.

GNOME has no tray. Kachel keeps running when you close its window. Start it again to get the window back, or press **Settings → General → Quit Kachel**.

## What was tested

| System | Tests | Package installed on a fresh system, plugin page opened |
|---|---|---|
| CachyOS with Plasma | ✅ with a real Stream Deck XL | ✅ |
| Debian 13, Fedora 44, openSUSE Tumbleweed | ✅ | ✅ |
| Ubuntu 26.04 | ✅ | ✅ in a virtual machine |
| Ubuntu 24.04 | | ✅ in a virtual machine |

The extension was tested in GNOME 46, 48 and 50, X11 with the window manager Openbox. Not tested: hotkeys through GNOME's permission window, Cinnamon, Xfce, MATE and COSMIC, and a real deck on anything but CachyOS. If you use one of these, please [tell how it went](https://github.com/MineMax6543/kachel/issues).
