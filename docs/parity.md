# Comparison with Elgato's app

As of 26 December 2026. The Kachel column comes from its code and tests. The Elgato column comes from public pages and general knowledge of versions 7 and 8, not from a side-by-side test, so please report mistakes.

✅ works · 🟡 partly · ❌ missing · ⛔ not possible or not planned

## Decks

| | Kachel | Notes |
|---|---|---|
| Stream Deck XL | ✅ | |
| Other models with keys | ❌ | Nobody has tested them yet |
| Dials, touch strip, pedals, info bar | ❌ | |
| Several decks at once | 🟡 | Built in, but only tested with simulated decks |
| Deck on the screen or phone | ❌ | `--virtual-deck` is only for testing |

## Keys and profiles

| | Kachel | Notes |
|---|---|---|
| Profiles, pages, folders | ✅ | Pages without a limit |
| Profiles that follow the active app | ✅ | |
| Default profile | ✅ | |
| Own titles, fonts and pictures | ✅ | Also animated GIFs |
| Undo and redo | ✅ | Keys and pages |
| Screensaver | ✅ | One picture |
| Icon library and icon packs | ❌ | Choose picture files instead |
| Import `.streamDeckProfile` | 🟡 | Not Key Logic, dials, or actions unknown to Kachel |
| Import a backup of all profiles | 🟡 | Untested, for lack of a sample |
| Export `.streamDeckProfile` | ❌ | Kachel has its own format |

## Built-in actions

| | Kachel | Notes |
|---|---|---|
| Open app, file, website | ✅ | Also Steam games |
| Hotkey, hotkey switch, text | ✅ | |
| Media keys, volume | ✅ | Also for single apps |
| Multi-action, switch, random, delay | ✅ | |
| Key Logic | ✅ | |
| Timer | ✅ | |
| Brightness, switch profile, page keys | ✅ | |
| Play a sound file | ❌ | **Run Command** with `pw-play file.wav` does it |
| Run a command | ✅ | |
| Task manager on the deck | ✅ | Only in Kachel |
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
| Commands for dials | ❌ | |
| Secrets from Elgato's developer portal | ⛔ | They need Elgato's service |
| Store in the app, automatic updates | ❌ | |
| Integrations such as OBS | 🟡 | Through plugins; none are built in |

[plugins.md](plugins.md) lists every event, command and manifest field.

## New in Elgato's version 8

| | Kachel |
|---|---|
| Suggested setups with one click | ❌ |
| Setup by an AI app | ❌ |
