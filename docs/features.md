# What makes Kachel special

What you get here because Kachel is made for Linux. Most of it works on every desktop; [what works where](distributions.md) lists the exceptions. For the usual Stream Deck functions, see the [comparison](parity.md).

## Deck apps

A deck app runs on the deck itself: it fills all keys and changes them by itself. One column at the edge is only for finding your way: the key at the top leads back, the two at the bottom scroll, if there is more to see. Choose the side in **Settings → Deck → Navigation**. Unlike a folder, there is nothing to set up or edit. Actions that open one carry the tag **Deck App** in the window; search for it to find them all.

Deck apps need a deck with at least 5 × 3 keys: Stream Deck, XL or + XL. On Mini, Neo, + and Pedal they are greyed out. If one gets there with an imported profile, the key stays but does not open.

Plugins can bring deck apps, too. The [Deck App standard](deck-apps.md) says how, and is open for other programs to use.

### Mixer

Like a mixing desk, with a column each for the speakers, the microphone and every app that plays something. Hold **+** or **−** to go on. An app that falls silent keeps its place, so that no other one moves under your finger.

### Windows

All open windows with their titles, from every virtual desktop. Press one to bring it to the front, and again to minimize it. The one in front is blue, minimized ones are dim.

### Task Manager

- The top row shows the load of the processor, its temperature, memory, graphics card, disk and network. Press one of them for a page of its own, for example with every drive or the power and memory of the graphics card.
- The other keys show the busiest programs, 21 at a time on an XL and 24 on a + XL, sorted by processor or memory. All processes of an app count as one.
- On an XL or + XL, graphs run over a whole row: for the processor, memory, graphics card, disks, download, upload, and the processor load and memory of a program. Everything about one part is on one page, without turning over.
- Press a program to see more about it, or to quit it. If an app does not react, you can force it. Kachel itself and parts of the system cannot be quit here.

All of them stay open when another app comes to the front. When you go back, you are where you left off.

## Deck on the screen

Right-click the tray icon and choose **Show Deck on Screen** to use your keys with the mouse. The deck floats above all windows, and you can drag it anywhere, also to another screen.

It never takes the keyboard away from your app, so hotkeys and text go where you were typing, and the profile of that app stays.

To open it with a shortcut, set one for the command `kachel --screen-deck`. In Plasma, choose **Show or Hide Deck on Screen** in **System Settings → Keyboard → Shortcuts → Add New → Application**.

## Part of your desktop

| Feature | What it does |
|---|---|
| **KDE Shortcut** | Plasma only: does what any of its global shortcuts does, even if no keys are assigned to it |
| **Virtual Desktop** and **Activity** | Switch to them with a key |
| **Hotkey** and **Type Text** on Wayland | Work in any app, after you allow it once. On X11 without asking |
| **Now Playing** | Shows the cover and title from any media player that your desktop knows |
| **Volume** | For speakers, microphone, or a single app while it plays |
| **System Monitor** | Every sensor that Plasma knows, on any desktop, such as load, temperatures or network speed, with a graph of the last minute |
| **Profiles for apps** | The deck changes with the active window, and goes back afterwards |
| **Your colors** | The window follows your color scheme, and plugins get your accent color |

## On the deck

- **Key Logic:** different actions for press, double press and hold, with several steps each.
- **Timers keep running** on hidden pages, and notify you at the end.
- **Carousel, own brightness, last used page:** options for each profile.
- **Pages without a limit,** with keys to turn them added for you if you like. With the carousel, the last page can have a key that leads back to the first.
- **One picture behind all keys,** for each profile.
- **Almost 6,000 icons** to choose from, and room for more [icon packs](icon-packs.md).
- **Sounds** on a key, with volume and repeat.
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
