# Writing plugins for Kachel

Kachel runs plugins made for Elgato's Stream Deck SDK. A plugin is a program that talks to Kachel through a local WebSocket, so most plugins need no changes, or few.

- [Quick start](#quick-start)
- [What runs and what does not](#what-runs-and-what-does-not)
- [Bring an existing plugin to Linux](#bring-an-existing-plugin-to-linux)
- [Manifest](#manifest)
- [Starting and stopping](#starting-and-stopping)
- [Events your plugin gets](#events-your-plugin-gets)
- [Commands your plugin can send](#commands-your-plugin-can-send)
- [Deck apps](#deck-apps)
- [Dials](#dials)
- [Settings pages](#settings-pages)
- [Pictures and titles](#pictures-and-titles)
- [Test and debug](#test-and-debug)
- [Package and share](#package-and-share)

## Quick start

[examples/dev.kachel.hello.sdPlugin](https://github.com/MineMax6543/kachel/tree/main/examples/dev.kachel.hello.sdPlugin) is a complete plugin without dependencies: a key that counts, and a settings page. It needs Node.js 22 or newer.

1. Pack it. A plugin file is a zip file with one `.sdPlugin` folder in it.

   ```sh
   cd examples
   bsdtar --format zip -cf hello.streamDeckPlugin dev.kachel.hello.sdPlugin
   ```

2. Drop `hello.streamDeckPlugin` onto Kachel's window and confirm.
3. Drag **Hello Kachel → Counter** onto a key and press it.

For your own plugin, copy the folder and change the UUID in the folder name, `UUID`, and the `UUID` of each action. Use a domain you own, written backwards, such as `com.example.weather`.

You can also use [Elgato's SDK for Node.js](https://docs.elgato.com/streamdeck/sdk/introduction/getting-started/) (`@elgato/streamdeck`). Kachel was tested with several of Elgato's sample plugins that use it.

## What runs and what does not

| Plugin | Runs |
|---|---|
| Node.js (`CodePath` ends in `.js`, `.mjs` or `.cjs`) | Yes, with the Node.js installed on the computer |
| HTML (`CodePath` ends in `.html` or `.htm`) | Yes, in a browser process of its own without a window |
| Linux program (`CodePaths` or `CodePathLin`) | Yes |
| Only a Windows or macOS program | No |
| Encrypted by Elgato's Marketplace | No, and Kachel does not try to get around that |

A Node.js plugin can still fail if it brings `.node` add-ons or helper programs for Windows or macOS only. Kachel warns about that before installing.

Only the Stream Deck XL was tested on the device. The other models, including those with dials, were tested with a simulated deck: `kachel --virtual-deck --model plus`. Actions that work only on dials are not offered on a deck without any.

## Bring an existing plugin to Linux

1. **Give it something to run.** Scripts are found in `CodePath`, `CodePathWin` or `CodePathMac`. For a compiled program, add a Linux build:

   ```json
   "CodePaths": {
       "x86_64-unknown-linux-gnu": "bin/weather-x86_64",
       "aarch64-unknown-linux-gnu": "bin/weather-aarch64"
   }
   ```

   `"CodePathLin": "bin/weather"` works too, for a single build. Neither is part of Elgato's SDK; OpenDeck introduced them. A Linux program wins over a script.

2. **Handle the platform.** `application.platform` in `-info` is `linux`. Code that only knows `windows` and `mac` should fall back to something sensible.
3. **Check paths and commands.** File names are case-sensitive, and `%APPDATA%`, PowerShell and AppleScript do not exist.
4. **Name apps the Linux way** in `ApplicationsToMonitor`, such as `obs` or `firefox`.

You do not need to add Linux to `OS`; Kachel ignores that list.

## Manifest

Kachel reads `manifest.json` from the plugin folder. `UUID` may contain letters, digits, `.`, `-` and `_`.

**Plugin**

| Field | Kachel |
|---|---|
| `Name`, `Actions` | Required, with at least one action |
| `UUID` | The name of the folder is used if it is missing |
| `Version`, `Author`, `Description`, `Icon` | Shown when installing and in the settings |
| `Category`, `CategoryIcon` | The group in the action list. The name of the plugin is used if it is missing |
| `CodePath`, `CodePathWin`, `CodePathMac` | See above |
| `CodePaths`, `CodePathLin` | Linux programs |
| `Nodejs.Version` | Kachel warns when installing if another major version is present |
| `Nodejs.Debug` | Ignored, because published plugins often leave it on and it opens a port |
| `PropertyInspectorPath` | Settings page for all actions that have none of their own |
| `Profiles` | Those whose `DeviceType` fits the deck can be shown with `switchToProfile` |
| `ApplicationsToMonitor` | The names of all systems are used together. Upper and lower case do not matter, nor does `.exe` at the end |
| `OS`, `Software`, `SDKVersion`, `DefaultWindowSize` | Ignored |

**Action**

| Field | Kachel |
|---|---|
| `UUID`, `Name`, `Icon`, `Tooltip` | Supported. Actions without a UUID are left out |
| `States` | Supported. With two states, a press changes between them |
| `DisableAutomaticStates` | Leaves that change to your plugin |
| `PropertyInspectorPath`, `UserTitleEnabled`, `VisibleInActionsList` | Supported |
| `SupportedInMultiActions` | If `false`, the action cannot be a step of a multi-action. It can still be used in Key Logic |
| `Controllers` | `Keypad`, `Encoder` or both. `Keypad` if it is missing |
| `Encoder` | `layout`, `Icon`, `background` and `TriggerDescription`, see [Dials](#dials) |
| `OS` | Ignored |

**State:** `Image`, `Name`, `Title`, `ShowTitle`, `TitleAlignment`, `TitleColor`, `FontFamily`, `FontSize`, `FontStyle` and `FontUnderline` are supported. `MultiActionImage` is ignored.

**Translations:** files such as `de.json` next to the manifest replace names, descriptions, tooltips and state titles. Kachel asks for `de`, `en`, `es`, `fr`, `ja`, `ko`, `zh_CN` or `zh_TW`.

## Starting and stopping

Kachel starts your program in the plugin folder with these arguments:

```
-port <port> -pluginUUID <id> -registerEvent <event> -info <JSON>
```

Connect to `ws://127.0.0.1:<port>` and send this as the first message, within 10 seconds of connecting and 30 seconds of starting:

```json
{ "event": "<registerEvent>", "uuid": "<pluginUUID>" }
```

`pluginUUID` is a new ID each time, not the UUID in your manifest. HTML plugins get the four values as arguments of `connectElgatoStreamDeckSocket(port, uuid, event, info)` instead.

What to know about `-info`:

| Value | In Kachel |
|---|---|
| `application.platform` | `linux` |
| `application.platformVersion` | Version of the Linux kernel |
| `application.version` | `7.1.0.0`, the version of Elgato's app whose behavior Kachel follows |
| `application.language` | One of the languages above |
| `colors.highlightColor` | The accent color of the desktop |
| `deckApps.version` | The version of the [Deck App standard](deck-apps.md) |
| `devices[].type` | The number of the model in Elgato's SDK, such as `2` for the XL |

**The end:** Kachel sends `SIGTERM` and kills the program 1.5 seconds later if it still runs. If the connection closes, Kachel ends the program too.

**Crashes:** Kachel restarts the program after 1, 3, 10, 30 and 60 seconds. After that it stays off until the user presses **Restart Plugin**.

## Events your plugin gets

| Event | When |
|---|---|
| `willAppear`, `willDisappear` | A key with your action comes into view or goes away |
| `keyDown`, `keyUp` | It is pressed, and it is released. Each is sent the moment it happens, while most of Kachel's own actions wait for the release |
| `dialDown`, `dialUp`, `dialRotate`, `touchTap` | The same for dials, see [Dials](#dials) |
| `deckAppDidOpen`, `deckAppDidClose`, `deckAppDidGoBack`, `deckAppKeyTap`, `deckAppKeyDown`, `deckAppKeyUp`, `deckAppKeyLongPress`, `deckAppPopoutDidClose` | Only for [deck apps](#deck-apps) |
| `didReceiveSettings`, `didReceiveGlobalSettings` | Someone else changed the settings, or you asked for them |
| `didReceiveResources` | The same for resources |
| `titleParametersDidChange` | The user changed the title or its style |
| `sendToPlugin` | Your settings page sent something |
| `propertyInspectorDidAppear`, `propertyInspectorDidDisappear` | Your settings page opened or closed |
| `deviceDidConnect`, `deviceDidDisconnect` | A deck came or went |
| `applicationDidLaunch`, `applicationDidTerminate` | An app from `ApplicationsToMonitor` started or quit. Checked every 2 seconds |
| `didReceiveDeepLink` | Someone opened `streamdeck://plugins/message/<your UUID>/…` |
| `systemDidWakeUp` | The computer woke up |

Never sent: `deviceDidChange`.

Details that often matter:

- **`state`** is only in the payload if the action has more than one state.
- **Inside a multi-action,** `isInMultiAction` is `true`, `coordinates` are missing, and `keyDown` and `keyUp` carry `userDesiredState`.
- **Whoever saves settings does not hear about it.** If your plugin calls `setSettings`, the settings page gets `didReceiveSettings`, and the other way round.
- **After a restart** you get `deviceDidConnect` and then `willAppear` for each visible key again.

## Commands your plugin can send

| Command | Notes |
|---|---|
| `setTitle`, `setImage` | Without `state`, they apply to all states. A title or picture chosen by the user wins |
| `setState` | Has no effect inside a multi-action, where the user chooses the state |
| `showOk`, `showAlert` | Shown for a moment |
| `setFeedback`, `setFeedbackLayout`, `setTriggerDescription` | Only for dials, see [Dials](#dials) |
| `setSettings`, `getSettings` | Per key, saved in the profile. Exported profiles contain them |
| `setGlobalSettings`, `getGlobalSettings` | Per plugin, in a file only the user can read. The place for passwords and tokens |
| `setResources`, `getResources` | Kept with the key. The files themselves are not packed into exported profiles |
| `sendToPropertyInspector` | Needs an open settings page |
| `switchToProfile` | A profile from your manifest, or one of the user's by its name. Without `profile`, it goes back |
| `openUrl` | `http`, `https` and `mailto` only |
| `logMessage` | Writes to the log of your plugin |

The four `get…` commands take an `id` and return it with the answer.

`setDeckApp`, `updateDeckAppKeys`, `closeDeckApp`, `openDeckAppPopout` and `closeDeckAppPopout` fill the whole deck, see [Deck apps](#deck-apps).

Ignored: requests for secrets.

Your plugin can only read and change keys with its own actions. A message can have up to 32 MiB.

## Deck apps

An action can fill the whole deck with keys and react to them, like Kachel's task manager. Name it in a file `deck-apps.json` next to the manifest:

```json
{ "version": 1, "actions": ["com.example.radio.stations"] }
```

Share a plugin with this file as [`.kachelPlugin`](#package-and-share), not as `.streamDeckPlugin`.

Your plugin then gets `deckAppDidOpen` in place of `keyDown` and answers with `setDeckApp`.

- [Your first deck app](deck-app-tutorial.md) shows how, step by step.
- The [Deck App standard](deck-apps.md) defines all events, commands and rules.
- [examples/dev.kachel.scores.sdPlugin](https://github.com/MineMax6543/kachel/tree/main/examples/dev.kachel.scores.sdPlugin) is a complete example.

## Dials

An action works on dials if `Controllers` in the manifest contains `Encoder`. Events then have `"controller": "Encoder"`, and `coordinates.column` counts the dials from the left.

| Event | More in the payload |
|---|---|
| `dialRotate` | `ticks`, above 0 when turned clockwise, and `pressed` |
| `dialDown`, `dialUp` | |
| `touchTap` | `tapPos`, `[x, y]` in the part above the dial, and `hold` |

The strip above a dial has 200 × 100 pixels. A layout says what is where, and `setFeedback` fills it in:

```json
{ "event": "setFeedback", "context": "…", "payload": { "title": "Volume", "value": "40 %", "indicator": 40 } }
```

- **Layouts:** `$X1`, `$A0`, `$A1`, `$B1`, `$B2`, `$C1`, or a JSON file of your own as in [Elgato's SDK](https://docs.elgato.com/streamdeck/sdk/references/touch-strip-layout). Change it with `setFeedbackLayout`.
- **Items:** `text`, `pixmap`, `bar` and `gbar`.
- **`setTitle` and `setImage`** fill the items `title` and `icon`. A title or picture chosen by the user wins.
- **`setTriggerDescription`** changes what the editor says about turning, pressing, touching and holding.

## Settings pages

A settings page is an HTML file below the key in the editor. Kachel loads it and calls:

```js
connectElgatoStreamDeckSocket(port, uuid, registerEvent, info, actionInfo)
```

All arguments are strings; `info` and `actionInfo` contain JSON. Register as a plugin does, with `uuid`. A page can use the commands for settings, global settings and resources, plus `sendToPlugin`, `openUrl` and `logMessage`. It only ever speaks for its own key.

- Every plugin has its own cookies and storage.
- `window.open` works for pages of your plugin. Web addresses open in the user's browser.
- An `<input type="file">` returns the full path as `C:\fakepath\<percent-encoded path>`, as in Elgato's app.
- Elgato's usual dark background, `rgb(45, 45, 45)`, becomes transparent so that the page matches Kachel's window. Other colors stay.
- To look like the rest of the window, use Kachel's colors. They change with the desktop between light and dark. Outside of Kachel there are none, so give a second one: `color: var(--kachel-text, #d8d8d8)`.

  | Variable | Use |
  |---|---|
  | `--kachel-background`, `--kachel-text` | The page |
  | `--kachel-field`, `--kachel-line` | Inside and border of inputs and buttons |
  | `--kachel-highlight` | What is selected |
  | `--kachel-scheme` | `light` or `dark`, for `color-scheme` |

- `sdpi-components` works.

## Pictures and titles

- Keys have 72 to 120 pixels, 96 on the XL, and the editor shows them larger. Pictures of 192 × 192 pixels look sharp in both.
- `setImage` takes a data address (`data:image/png;base64,…`, `data:image/svg+xml,…`), SVG text, or a path in your plugin. The format is found from the content.
- In the manifest, leave out the file extension. Kachel looks for `.svg`, `@2x.png`, `.png`, `.gif`, `.jpg`, `.jpeg` and `.webp`, in this order.
- Animated GIFs play, also from `setImage`. The shortest time for one picture is 50 ms.
- SVG is drawn by librsvg, without scripts. Use common fonts, or turn text into paths.

## Test and debug

**Without packing every time:** quit Kachel from the system tray or in **Settings → General**, and link your folder into the plugin folder. After the next start, Kachel uses it from there.

```sh
ln -s "$PWD/com.example.weather.sdPlugin" ~/.local/share/kachel/plugins/
```

- After changing code, press **Settings → Plugins → Restart Plugin**. After changing `manifest.json` or `deck-apps.json`, restart Kachel.
- To remove it, quit Kachel and delete the link.

**Without a deck:** `kachel --virtual-deck` shows a simulated one, and `--model` chooses which. Turn dials with the mouse wheel in the [deck on the screen](reference.md#deck-on-the-screen).

**Logs:** what your program prints, `logMessage`, and what Kachel says about your plugin all end up in `~/.local/state/kachel/logs/<UUID>.log`, also under **Settings → Plugins → Show Log**. Do not log passwords; users attach these files to bug reports.

**Settings pages:** start Kachel in a terminal with `QT_LOGGING_RULES='qml.debug=true'` to see `console.log` of your page.

| Problem | Likely cause |
|---|---|
| Starts, then ends after 30 seconds | It never registered, or used the UUID from the manifest instead of `-pluginUUID` |
| Nothing happens on a key press | It sent the wrong `context`. Use the one from the event |
| `setImage` shows nothing | The user chose a picture for the key, or the data is damaged |
| "Node.js is not installed" | Install the package `nodejs` |

## Package and share

- The file is a zip file ending in `.streamDeckPlugin`, with exactly one `<UUID>.sdPlugin` folder at the top. [Elgato's command line tool](https://docs.elgato.com/streamdeck/cli/intro/) makes one with `streamdeck pack`, or use `bsdtar` as above.
- **With [deck apps](#deck-apps),** the name must end in `.kachelPlugin` instead. The content is the same, but Elgato's app does not open it. Kachel refuses a `.streamDeckPlugin` file that contains `deck-apps.json`. Pack it with `bsdtar`, because `streamdeck pack` always makes a `.streamDeckPlugin` file.
- A `.kachelPlugin` file may also hold a plugin without deck apps that is only for Kachel.
- Installing a newer file replaces the plugin. Keys and settings stay, but files that your plugin wrote into its own folder are lost.
- Uninstalling deletes the plugin, its global settings and its logs.
- Share the file outside Elgato's Marketplace, such as on GitHub: files that the Marketplace encrypts cannot be installed here.

Plugins run with all rights of the user. Say in your description what yours does and which servers it talks to.
