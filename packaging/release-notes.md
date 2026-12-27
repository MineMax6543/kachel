The first downloads of Kachel, an app for the Stream Deck that runs Stream Deck plugins. This is an **alpha version**: expect faults, and please [report them](https://github.com/MineMax6543/kachel/issues).

> [!IMPORTANT]
> Only the **Stream Deck XL on Linux** was tried with a real deck. On Windows and macOS, Kachel starts and its tests pass, but nobody has plugged in a deck there yet. If you do, please tell how it went.

## Which file?

| System | File |
|---|---|
| Windows (64-bit) | `kachel-@VERSION@-windows-x86_64.exe` |
| Mac with an Apple chip | `kachel-@VERSION@-macos-arm64.dmg` |
| Arch Linux, CachyOS, Manjaro | `kachel-@VERSION@-arch-x86_64.pkg.tar.zst` |
| Debian 13 | `kachel-@VERSION@-debian13-x86_64.deb` |
| Ubuntu 26.04 | `kachel-@VERSION@-ubuntu26.04-x86_64.deb` |
| Ubuntu 24.04, Linux Mint 22 | `kachel-@VERSION@-ubuntu24.04-x86_64.deb` |
| Fedora 44 | `kachel-@VERSION@-fedora44-x86_64.rpm` |
| openSUSE Tumbleweed | `kachel-@VERSION@-opensuse-tumbleweed-x86_64.rpm` |

There is none for Macs with an Intel chip or for Linux on ARM.

## Install

- **Windows:** start the file. The installer is not signed, so Windows may warn you: choose **More info → Run anyway**.
- **macOS:** open the file and drag Kachel to your applications. It is not signed by a developer known to Apple, so the first start is blocked: go to **System Settings → Privacy & Security** and choose **Open Anyway**. Hotkeys and typing text also need your permission there, under **Accessibility**.
- **Linux:** see [how to install the package](https://minemax6543.github.io/kachel/distributions.html#install).

Quit Elgato's app or OpenDeck first, because only one app can use the deck. Most plugins need [Node.js](https://nodejs.org) 20 or newer. The packages for Linux bring or suggest it; on Windows and macOS, install it yourself.

## Not on Windows and macOS yet

The task manager and the list of windows on the deck, system values, and showing what is playing. On macOS, the volume of single apps too. [How far each system is](https://minemax6543.github.io/kachel/porting.html)

`SHA256SUMS` has the checksums of all files.

<sub>Not affiliated with Elgato. Stream Deck is a trademark of Corsair Memory, Inc.</sub>
