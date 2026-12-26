# The `.streamDeckProfile` format

Elgato does not document this format. These notes come from 26 public profiles with format versions 1.0, 2.0 and 3.0. `rust/src/elgato.rs` follows them.

## Container

A zip file with one folder per profile, `<UUID>.sdProfile/`, each with a `manifest.json`.

| Version | Difference |
|---|---|
| 1.0 | Files made on Windows use `\` in the names inside the zip. |
| 2.0 | Pages in `Profiles/<encoded page ID>/`. |
| 3.0 | Everything is below `Profiles/`, plus a `package.json` at the top. Page folders are called like the page ID in capitals. |

The encoded page ID of version 2.0 is the UUID in Base32hex with `V` written as `W`, `U` written as `V`, and a `Z` at the end.

## Pages

**2.0 and 3.0:** the profile manifest has `Pages{Current, Default, Pages[]}` with page IDs in order. Each page folder has a manifest with `Controllers[{Type, Actions}]`. `Type` is `Keypad` for keys; others are dials.

**1.0:** the profile manifest has `Actions` itself. Further pages and folders are complete profiles in `Profiles/<UUID>.sdProfile`. A page leads to the next one through its `page.next` key (`Settings.ProfileUUID`).

`Actions` maps `"<column>,<row>"`, counted from 0 at the top left, to an action.

## Actions

| Field | Meaning |
|---|---|
| `UUID` | The action. Elgato's own start with `com.elgato.streamdeck.` |
| `Name`, `Plugin{Name, UUID}` | For display |
| `Settings`, `Resources` | Passed to the plugin unchanged |
| `State` | Index of the current state |
| `States[]` | Look of each state, see below |
| `Actions[{Actions[]}]` | Steps of a multi-action |

A state has `Image` (a path relative to the page folder), `Title`, `TitleAlignment` (`top`, `middle`, `bottom`), `TitleColor`, `ShowTitle`, `FontFamily`, `FontSize`, `FontStyle` and `FontUnderline`. Version 1.0 calls these `FFamily`, `FSize`, `FStyle`, `FUnderline` (`on`/`off`) and `TitleShow` (`hide`), and keeps pictures in `<column>,<row>/CustomImages/`.

## Settings of the built-in actions

| UUID after `com.elgato.streamdeck.` | Settings |
|---|---|
| `system.hotkey` | `Hotkeys[]` with `QTKeyCode` (a `Qt::Key`, 33554431 for none), `KeyShift`, `KeyCtrl`, `KeyOption` (Alt), `KeyCmd` (Meta). `VKeyCode` 0x60 to 0x6f means the number pad. |
| `system.text` | `pastedText`, `isSendingEnter` |
| `system.website`, `system.open` | `path` |
| `system.multimedia` | `actionIdx`: 0 previous, 1 play/pause, 2 next, 3 stop, 4 mute, 5 louder, 6 quieter |
| `system.keybrightness` | `actionIdx`: 0 brighter, 1 darker, 2 maximum, 3 high, 4 medium, 5 low, 6 minimum |
| `profile.openchild` | `ProfileUUID`: page of the folder |
| `profile.backtoparent` | none |
| `profile.rotate` | `ProfileUUID`: profile to switch to |
| `page.next`, `page.previous` | none, apart from version 1.0 |
| `system.hotkeyswitch` | `Hotkeys[]` as above, for both states |
| `system.timer` | `duration` in seconds |
| `multiactions.routine`, `routine2`, `random` | none; the steps are in `Actions` |
| `multiactions.delay` | `duration` in milliseconds; only as a step |

## Not imported

Key Logic, dials and other actions without a counterpart keep their look and settings, but do nothing. The import names them. Backups of all profiles (`.streamDeckProfilesBackup`) are read the same way; this is untested, because no sample was available.

# The `.kachelProfile` format

Made by Kachel for one or more profiles, for example as a backup. `rust/src/bundle.rs` reads and writes it. A zip file with:

| File | Content |
|---|---|
| `kachel.json` | `format` (1), `columns` and `rows` of the deck, `actions`: names of the used actions by UUID |
| `profiles/0.json`, `1.json`, … | The profiles in order, as in `~/.config/kachel/decks/` |
| `images/` | Their pictures. A profile refers to them as `images/<name>`. |

`options` of a profile, all optional:

| Field | Meaning |
|---|---|
| `carousel` | Turning pages goes on at the other end; `true` if missing |
| `resume` | Comes back with the page that was shown last; `false` if missing |
| `brightness` | Percent; the brightness of the deck if missing |
| `pageKeys` | Adding a page adds keys for the previous and next page; `true` if missing |
| `lastPageKey` | With `carousel` and `pageKeys`, the last page has a key for the next page, too; `false` if missing |

An action made of others has `steps`, a list of actions. `lane` of a step says which list it belongs to, counted from 0: the two lists of a switch, or press, double press and hold. It is 0 if missing.

When reading, other paths to pictures are dropped, and IDs that are no UUIDs are replaced, because the ID of a profile becomes a file name. Profiles that are on the deck already come in as copies with new IDs. A higher `format` is refused.

The settings of keys are included and may contain passwords. Settings of the plugins themselves are not.
