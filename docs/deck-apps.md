# Deck App standard

**Version 1** · Used by Kachel 0.1.0

A deck app is an action that fills the whole Stream Deck and changes its keys by itself, such as a list to browse or a control panel. This page defines how a plugin provides one. New to this? Start with [your first deck app](deck-app-tutorial.md).

- [Terms](#terms)
- [The deck](#the-deck)
- [Declare a deck app](#declare-a-deck-app)
- [Life of a deck app](#life-of-a-deck-app)
- [Events](#events)
- [Commands](#commands)
- [Keys](#keys)
- [Pages, going back and scrolling](#pages-going-back-and-scrolling)
- [Errors and limits](#errors-and-limits)
- [Versions and other apps](#versions-and-other-apps)
- [Design rules](#design-rules)
- [Checklists](#checklists)

## Terms

- **Host:** the program that controls the deck and runs plugins, such as Kachel.
- **Plugin:** a program that talks to the host over the WebSocket of the [Stream Deck plugin protocol](plugins.md). Deck apps add events and commands to it and change nothing else.
- **Content area:** the keys that the plugin fills.
- **Navigation column:** the keys that belong to the host.
- **Must**, **should** and **may** say what is required, what is recommended, and what is allowed.

## The deck

![A Stream Deck XL with a deck app: a column at the edge with the keys back, free, up and down, and seven columns for the app](images/deck-app-layout.svg)

One column at the edge is the navigation column. The host draws it and handles its keys. The plugin never hears about them.

| Key | What it does |
|---|---|
| Top | Goes back |
| Second from the bottom | Scrolls up. Only there if the keys do not fit |
| Bottom | Scrolls down. Only there if the keys do not fit |
| Others | Stay empty |

The user chooses whether the column is on the left or on the right. A plugin is told the side in `deckAppDidOpen` and can use it for the order of its keys, but must work with either.

A deck needs at least 5 × 3 keys. The content area is one column smaller:

| Deck | Keys | Content area |
|---|---|---|
| Stream Deck | 5 × 3 | 4 × 3 |
| XL | 8 × 4 | 7 × 4 |
| + XL | 9 × 4 | 8 × 4 |
| Mini, Neo, +, Pedal | fewer | No deck apps |

A plugin must use the size it is told in `deckAppDidOpen`, because other sizes may follow. Dials and touch strips are not part of this version; they keep the actions they have.

## Declare a deck app

Put a file named `deck-apps.json` next to `manifest.json`:

```json
{
    "version": 1,
    "actions": ["com.example.radio.stations"]
}
```

| Field | Meaning |
|---|---|
| `version` | The version of this standard, a whole number. Required |
| `actions` | UUIDs of actions in the manifest that are deck apps. Upper and lower case do not matter. Required |

The actions themselves are described in the manifest as usual, with a name, an icon and, if you like, a settings page. They must support keys (`Keypad`). A plugin may have deck apps and normal actions.

It is a file of its own because Elgato's tools refuse a manifest with fields they do not know.

### The file to share

A plugin with deck apps is shared as a **`.kachelPlugin`** file, so that nobody installs it in an app that cannot show them. It is a zip file with exactly one `<UUID>.sdPlugin` folder at the top, the same as a `.streamDeckPlugin` file with another name:

```sh
bsdtar --format zip -cf radio.kachelPlugin com.example.radio.sdPlugin
```

- A `.streamDeckPlugin` file must not contain `deck-apps.json`. A host must refuse to install one that does.
- `streamdeck pack` from Elgato always makes a `.streamDeckPlugin` file, so do not use it for these plugins.
- If your plugin is useful without its deck apps, you can also offer a `.streamDeckPlugin` file for Elgato's app. Leave out `deck-apps.json`, and the deck apps in `manifest.json`.

### What the host does with it

The host treats a declared action like this:

- It is shown as a deck app, and not offered for decks that are too small.
- It cannot be put on a dial, or be a step of a multi-action.
- Its state does not change by itself when it is pressed.

## Life of a deck app

1. **The user presses and releases the key.** The host opens the app at once. It is empty except for the navigation column.
2. **The host sends `deckAppDidOpen`.** This replaces `keyDown` and `keyUp`, which are not sent for this action.
3. **The plugin answers with `setDeckApp`,** and sends more whenever something changes.
4. **The user presses keys.** The plugin gets an event for each.
5. **The app closes.** The host sends `deckAppDidClose`.

An app closes when

- the user goes back on a page without `back`, or a second time before the plugin has reacted,
- the plugin sends `closeDeckApp`,
- the user changes to another page or profile, or removes the key, or
- the deck is unplugged, or the plugin ends or is removed. A plugin that is not connected does not get the event.

Rules:

- **Only the user opens a deck app.** The host must ignore commands for one that is not open. So a late update cannot bring it back.
- **It belongs to one key.** `context` is that of the key. The same action on two decks can be open twice at the same time, and a plugin must keep them apart by `context`.
- **It stays open when another program comes to the front,** even if the profile underneath changes. The key can then get `willDisappear` while the app goes on. Only `deckAppDidClose` means that it is closed.
- **A sleeping or locked deck** keeps the app open but sends no taps. The plugin may go on sending updates.
- If the app cannot open, because the plugin is not running or the deck is too small, the host shows a warning on the key and sends nothing.

## Events

From the host to the plugin. All of them have `event`, `action`, `context` and `device` like other events about keys.

### deckAppDidOpen

```json
{
    "event": "deckAppDidOpen",
    "action": "com.example.radio.stations",
    "context": "…",
    "device": "…",
    "payload": {
        "version": 1,
        "size": { "columns": 7, "rows": 4 },
        "navigation": "left",
        "settings": {},
        "resources": {},
        "controller": "Keypad",
        "coordinates": { "column": 0, "row": 0 },
        "isInMultiAction": false
    }
}
```

`version` is the version of the standard in use. `size` is the content area. `navigation` is the side of the navigation column, `left` or `right`. It was added later, so if it is missing, use `left`. It does not change while the app is open. The other fields are those of `keyDown`.

### deckAppKeyTap

The user pressed and released a key without `hold`.

```json
{ "event": "deckAppKeyTap", "action": "…", "context": "…", "device": "…", "payload": { "key": "station:4" } }
```

`key` is the `id` of the key that was there **when it was pressed**, even if something else is there by now. A plugin must therefore expect IDs that it no longer shows.

### deckAppKeyDown, deckAppKeyUp

The same for keys with `hold`: once at the moment the key is pressed, and once when it is released. If the app closes in between, only `deckAppDidClose` comes, so a plugin must stop what it does while a key is held in both cases.

Keys are used one at a time. If the user presses another key, the host must end the hold with `deckAppKeyUp` first, and must drop a tap that was not finished.

### deckAppDidGoBack

The user wants to leave a page that has `back`. `page` is the page to leave.

```json
{ "event": "deckAppDidGoBack", "action": "…", "context": "…", "device": "…", "payload": { "page": "station:4" } }
```

### deckAppDidClose

The app is closed. There is no payload.

### deckAppKeyLongPress

*Since 1.1.* The user has held a key with `longPress` for half a second. It comes while the key is still held, so that something can appear under the finger. No `deckAppKeyTap` follows.

```json
{ "event": "deckAppKeyLongPress", "action": "…", "context": "…", "device": "…", "payload": { "key": "station:4" } }
```

### deckAppPopoutDidClose

*Since 1.1.* The [popout](#popouts) at `key` is closed, for whatever reason. If the whole app closes, only `deckAppDidClose` comes.

```json
{ "event": "deckAppPopoutDidClose", "action": "…", "context": "…", "device": "…", "payload": { "key": "station:4" } }
```

### Other events

`didReceiveSettings`, `titleParametersDidChange` and all others are sent as usual, also while the app is open.

## Commands

From the plugin to the host. `context` is the one from `deckAppDidOpen`. Settings pages cannot send these commands.

### setDeckApp

Shows a page, or replaces everything on it.

```json
{
    "event": "setDeckApp",
    "context": "…",
    "payload": {
        "page": "stations",
        "back": false,
        "keys": [
            { "id": "station:1", "title": "Jazz", "image": "data:image/svg+xml,…", "name": "Play Jazz" },
            null,
            { "id": "louder", "title": "+", "hold": true }
        ]
    }
}
```

| Field | Meaning |
|---|---|
| `keys` | The keys, row by row from the top left of the content area. Required |
| `page` | A name for the page, chosen by the plugin. An empty string if it is missing |
| `back` | `true` if the plugin can go back from here. `false` if it is missing |

### updateDeckAppKeys

Changes single keys of the shown page.

```json
{ "event": "updateDeckAppKeys", "context": "…", "payload": { "keys": [{ "id": "station:1", "title": "Jazz ▶" }] } }
```

Every entry must have an `id`. The other fields are those of a key. Fields that are missing stay as they are; `null` removes a text or picture. IDs that are not on the page are ignored.

### closeDeckApp

Closes the app. `deckAppDidClose` follows. There is no payload.

### openDeckAppPopout

*Since 1.1.* Opens a [popout](#popouts) at a key of the shown page, or replaces the one that is open.

```json
{
    "event": "openDeckAppPopout",
    "context": "…",
    "payload": {
        "key": "station:4",
        "options": [
            { "id": "favorite", "title": "Favorite" },
            { "id": "remove", "title": "Remove" },
            { "id": "quieter", "title": "−", "hold": true },
            { "id": "louder", "title": "+", "hold": true }
        ]
    }
}
```

| Field | Meaning |
|---|---|
| `key` | The `id` of the key that the options belong to. Required |
| `options` | 1 to 8 [keys](#keys), or `null` for a gap. Their IDs must differ from those on the page. Required |

`updateDeckAppKeys` changes options in the same way as other keys. Use it for changes, and `openDeckAppPopout` only when the user did something: otherwise, a late message opens again what the user has just closed.

### closeDeckAppPopout

*Since 1.1.* Closes the popout. `deckAppPopoutDidClose` follows. There is no payload.

### Other commands

`setTitle`, `setImage`, `showOk` and the others change the key that opened the app, not the app itself. The user sees that after closing it. `setSettings` works as usual.

## Keys

An entry in `keys` is an object, or `null` for an empty key.

| Field | Meaning |
|---|---|
| `id` | Names the key in events and updates. Must be unique on its page. Without it, the key can be seen but not pressed |
| `image` | The same as in `setImage`: a data address, SVG text, or a path in the plugin. Shown over the whole key |
| `title` | Text that the host draws, with `\n` between lines. At the bottom, or in the middle if there is no picture |
| `name` | What the key is, for people who cannot see it. If it is missing, `title` is used |
| `longPress` | *Since 1.1.* `true` if something else happens when the key is held for half a second. The plugin then gets `deckAppKeyLongPress` in place of `deckAppKeyTap`. If it is released sooner, the tap comes as usual |
| `hold` | `true` if it matters how long the key is held. The plugin then gets `deckAppKeyDown` and `deckAppKeyUp` in place of `deckAppKeyTap` |

- **`longPress`** has no effect together with `hold`.
- **Animated pictures** stand still. Only the first picture is shown.
- **Pressing** is shown by the host, which makes the key a little smaller. The plugin does not have to do anything.
- **Unchanged keys** are not drawn again, so sending a whole page often is fine.

**Tap or hold?** Use tap for everything that is done once. It acts when the key is released, as the host's own keys do, so all deck apps feel the same. Use `hold` only if the length matters, such as for a volume that keeps rising.

**Long press** *(since 1.1)* is for what is needed less often, such as a popout. Nobody can see that a key has one, so everything important should be possible without it.

## Popouts

*Since 1.1.* A popout is a menu for one key, like the one that a right click opens. The key stays where it is, up to 8 options appear beside it, and all other keys become dark.

![A deck with a popout: the key that was pressed, eight options in two columns to its right, and all other keys dark](images/deck-app-popout.svg)

The host places the options. The plugin does not have to know where its key is:

- They take **two columns** beside the key, row by row from the top left.
- They are on the side with **more room**. If both have the same, they are on the side away from the navigation column.
- With fewer than 8 options, the block is only as high as needed, and as close to the height of its key as possible.
- A deck with 3 rows shows only the **first 6**, so put the most important first.
- The third and fourth option are beside each other, which is a good place for less and more.

While a popout is open,

- the plugin gets the usual events for the options. It stays open afterwards, until the plugin sends `closeDeckAppPopout`,
- **pressing any other key closes it** and does nothing else. The same goes for the key to go back, without `deckAppDidGoBack`,
- the user cannot scroll,
- the plugin can still change the page below. The popout closes if its key is gone or cannot be seen, or if `page` changes, and
- the key it belongs to can show a value, such as the volume that the options change.

## Pages, going back and scrolling

A page is whatever the plugin shows under one `page` name. There is no need to announce pages.

**Going back.** On a page without `back`, the key at the top closes the app; the host does not ask. With `"back": true`, the host sends `deckAppDidGoBack`, and the plugin should answer at once with `setDeckApp` for another page.

**Nobody is trapped.** If the user goes back again before the plugin has shown another page, the host must close the app. A `setDeckApp` with the same `page` does not count as an answer. Pressing any other key begins anew.

**Scrolling.** A plugin sends all keys, and the host shows as many as fit. It scrolls by a whole content area. The plugin is not told.

| The plugin sends | The host shows |
|---|---|
| The same `page` | The same part as before, so updates do not move anything |
| Another `page` | Its beginning |
| Another `page` as the answer to `deckAppDidGoBack` | The part that the user saw last on that page |

So `page` must change when the content is about something else, and must not change when it is only refreshed or sorted anew.

## Errors and limits

- A command is used completely or not at all. A host must ignore one with a mistake and should write the reason into the log of the plugin.
- Mistakes are: `keys` is missing or not a list, an entry is neither an object nor `null`, two keys have the same `id`, an entry of `updateDeckAppKeys` has no `id`, or `openDeckAppPopout` names a key that is not on the page or has no options or more than 8.
- A field of a key with the wrong type counts as missing.
- A mistake in `deck-apps.json` should be written into the log, too. Actions that are not named correctly are normal ones.
- A host must accept 500 keys on a page, and may refuse more. Kachel does.
- A message can have up to 32 MiB in Kachel. Pictures of 192 × 192 pixels are sharp enough; SVG is smaller still.
- A plugin should not send more than about 10 updates per second.

## Versions and other apps

- **The version** is a whole number. It goes up only if plugins for the older one would no longer work.
- **Additions** do not change it. Hosts and plugins must ignore fields and events that they do not know. They are counted in `minor` instead. `deck-apps.json` has only `version`.
- **A host that does not know the version** in `deck-apps.json` treats the actions as normal ones, and sends `keyDown` and `keyUp`.
  A plugin should do something sensible on `keyDown` then, such as `showAlert`.
- **Elgato's app** has no deck apps. It does not open `.kachelPlugin` files, see [The file to share](#the-file-to-share).
- **To find out in advance,** look for `deckApps` in `-info`. Its `version` is the highest that the host knows:

  ```json
  "deckApps": { "version": 1, "minor": 1 }
  ```

  If `minor` is missing, it is 0. Such a host has no popouts, and sends a tap for keys with `longPress`.

| Version | What is new |
|---|---|
| 1.0 | The first one |
| 1.1 | [Popouts](#popouts), `longPress`, and `navigation` in `deckAppDidOpen` |

Elgato's SDK for Node.js (`@elgato/streamdeck`, looked at in version 3.0.9) offers no way to send commands of one's own. Talk to the WebSocket directly, as in the [example](https://github.com/MineMax6543/kachel/tree/main/examples/dev.kachel.scores.sdPlugin).

## Design rules

- **Answer at once.** Show something within a tenth of a second, even if it is only a title, and fill in slow data later.
- **Leave keys where they are.** A key that moves under a finger does the wrong thing. If a list is sorted anew, do it when the user is not pressing keys, or on request.
- **Use the rows.** Put what belongs together into one row, and fill rows with `null` so that they begin where you want. `size` tells you how long they are.
- **Put the most important first,** at the top. Not everybody scrolls.
- **One page for one thing.** One level below the first page is easy to follow; more than two are not.
- **Large and short.** A key is about 1.5 cm wide. Use one symbol, or a value with a short word.
- **Long presses are for extras.** Offer the same in another place, too, or do without.
- **Fill the whole key.** The deck has its own frame around every key, and Kachel rounds the corners in its window. A picture with round corners of its own looks rounded twice.
- **Do not rely on color alone.** Add a symbol or a word.
- **Always send a `name`** if the picture says more than the title.
- **No back or scroll keys of your own.** They are in the navigation column.
- **Protect what cannot be undone.** Ask on a page of its own, or let the user hold the key for a second.
- **Do nothing while closed** that only the app needs, such as asking a server every second.

## Checklists

**A plugin** follows this standard if it

- [ ] has a valid `deck-apps.json`,
- [ ] is shared as a `.kachelPlugin` file,
- [ ] sends commands only between `deckAppDidOpen` and `deckAppDidClose`,
- [ ] keeps apps apart by `context`,
- [ ] uses `size` and works on either side,
- [ ] gives every key that can be pressed a unique `id` and a `name` or `title`,
- [ ] ignores IDs, fields and events that it does not know,
- [ ] answers `deckAppDidGoBack` with another page, and
- [ ] stops held actions on `deckAppKeyUp` and on `deckAppDidClose`.

**A host** follows this standard if it

- [ ] announces `deckApps` in `-info`,
- [ ] installs `.kachelPlugin` files, and refuses `.streamDeckPlugin` files with a `deck-apps.json`,
- [ ] opens apps only when the user presses their key, and never because of a command,
- [ ] tells the side of the navigation column in `navigation`,
- [ ] keeps the navigation column to itself, with the key to go back always there,
- [ ] closes the app when the user goes back twice without an answer, and when the plugin ends,
- [ ] sends taps on release, with the `id` from when the key was pressed,
- [ ] sends `deckAppKeyUp` for every `deckAppKeyDown`, also when another key is pressed, unless the app closes,
- [ ] keeps the scroll position as described,
- [ ] places popouts as described, and closes them when any other key is pressed,
- [ ] ignores wrong commands as a whole, and
- [ ] offers `name` to screen readers where it shows the deck on the screen.
