# Comparison with Elgato's app

As of 26 December 2026. The Kachel column comes from its code and tests. The Elgato column comes from public pages and general knowledge of versions 7 and 8, not from a side-by-side test, so please report mistakes.

✅ works · 🧪 built from documentation, not tried on real hardware or in Elgato's app · 🟡 partly · ❌ missing · ⛔ not possible or not planned

## Decks

| | Kachel | Notes |
|---|---|---|
| Stream Deck XL | ✅ | |
| Stream Deck (first one, MK.2, Scissor Keys), Mini | 🧪 | |
| Stream Deck + and + XL, with dials and touch strip | 🧪 | |
| Stream Deck Neo | 🧪 | The info bar shows the page. It cannot be set up |
| Stream Deck Pedal | 🧪 | |
| Stream Deck Modules (6, 15 and 32 keys) | 🧪 | Treated like Mini, MK.2 and XL |
| Stream Deck Studio, Corsair devices with keys | ❌ | |
| Several decks at once | 🟡 | Built in, but only tested with simulated decks |
| Deck on the screen | 🟡 | Shows the connected deck above all windows. Elgato's has keys of its own |
| Deck on the phone | ❌ | |

## Keys and profiles

| | Kachel | Notes |
|---|---|---|
| Profiles, pages, folders | ✅ | Pages without a limit |
| Profiles that follow the active app | ✅ | |
| Default profile | ✅ | |
| Own titles, fonts and pictures | ✅ | Also animated GIFs |
| Undo and redo | ✅ | Keys and pages |
| Picture behind all keys | ✅ | For each profile |
| Screensaver | ✅ | One picture |
| Icon library | ✅ | Almost 6,000 icons come with Kachel |
| Icon packs | ✅ | `.streamDeckIconPack` files that are not encrypted |
| Import `.streamDeckProfile` | 🟡 | Not Key Logic, or actions unknown to Kachel. Dials are 🧪 |
| Import a backup of all profiles | 🟡 | Same limits as a single profile |
| Export `.streamDeckProfile` | 🧪 | Leaves out what Elgato's app does not have, such as deck apps, and lists it. Kachel's own exports are `.kachelProfile` files |

## Built-in actions

| | Kachel | Notes |
|---|---|---|
| Open app, file, website | ✅ | Also Steam games |
| Hotkey, hotkey switch, text | ✅ | |
| Media keys, volume | ✅ | Also for single apps |
| Multi-action, switch, random, delay | ✅ | |
| Key Logic | ✅ | |
| Timer | ✅ | |
| Brightness, sleep | ✅ | |
| Switch profile, go to page, page keys | ✅ | |
| Several actions on one dial | 🧪 | **Dial Actions**: turn left, turn right, press, touch |
| Play a sound file | ✅ | Without fading or a choice of the output device |
| Run a command | ✅ | |
| Deck apps: task manager, mixer, windows, and those of plugins | ✅ | Only in Kachel. For Stream Deck, XL and + XL |
| KDE shortcuts, virtual desktops, activities, sensors | ✅ | Only in Kachel, see [features](features.md) |

## Plugins

| | Kachel | Notes |
|---|---|---|
| Node.js and HTML plugins | ✅ | If not encrypted |
| Linux programs | ✅ | Only in Kachel and OpenDeck |
| Windows programs | ❌ | Would need Wine |
| macOS programs | ⛔ | |
| Plugins encrypted by the Marketplace | ⛔ | They only run in Elgato's app |
| Settings pages | ✅ | |
| Profiles that come with plugins | ✅ | Added when the plugin shows them |
| Events when apps start and quit | ✅ | |
| `streamdeck://` addresses | ✅ | |
| Events, commands and layouts for dials | 🧪 | Tested with a simulated deck |
| Secrets from Elgato's developer portal | ⛔ | They need Elgato's service |
| Store in the app, automatic updates | ❌ | |
| Integrations such as OBS | 🟡 | Through plugins; none are built in |

[plugins.md](plugins.md) lists every event, command and manifest field.

## New in Elgato's version 8

| | Kachel |
|---|---|
| Suggested setups with one click | ❌ |
| Setup by an AI app | ❌ |
