# Protocol reference

Working notes for the development of Kachel. If you write plugins, read [plugins.md](plugins.md) instead.

Sources: `docs.elgato.com/streamdeck/hid/{general,stream-deck-xl}` and `docs.elgato.com/streamdeck/sdk/references/{manifest,websocket/plugin,websocket/ui,websocket/changelog}`. Check details there while implementing.

## Stream Deck XL over HID (integers little-endian)

- 8×4 keys, 96×96 px JPEG, rotated 180° before upload.
- **Key image**, 1024-byte output report, zero-padded: `02 07`, key index u8, last-chunk flag u8, chunk size u16, chunk index u16, data (at most 1016 bytes, derived).
- **Full screen:** `02 08`, same layout, key index reserved. **Background `02 0D`** swaps the order: chunk index at +4, size at +6.
- **What Kachel uses for the whole screen:** 1024×600 px, JPEG, rotated 180°, sent with `02 08`. The screensaver and the picture left behind on exit work this way. Fill the screen with `03 05 <r> <g> <b>`.
- **Boot logo:** Elgato documents only showing it (`03 02`), not replacing it. An unofficial page names `02 09` for the 15- and 32-key modules, without a size limit or word on the XL. Kachel does not send it.
- **Input report:** `01 00`, u16 key count, then one byte per key (0 or 1). Max 512 bytes.
- **Feature reports**, max 32 bytes, zero-padded: brightness `03 08 <0-100>`; show logo `03 02` (use on exit); fill key `03 06 <key> <r> <g> <b>`; sleep duration `03 0D`.
- **Read:** serial `06` (length at +1, ASCII from +2); firmware `05` (ASCII, 8 bytes from +6); unit info `08`.

## Other models

From `docs.elgato.com/streamdeck/hid/`, and for the first Stream Deck and the Mini from their older protocol there. **None of this was tried on a device.** `rust/src/deck.rs` has the table of models.

| Model | Product IDs | Keys | Picture | Screen |
|---|---|---|---|---|
| XL | 006c 008f 00ba | 8 × 4 | 96, JPEG, turned by 180° | 1024 × 600 |
| MK.2, Scissor Keys, V2 | 0080 006d 00a5 00b9 | 5 × 3 | 72, JPEG, turned by 180° | 480 × 272 |
| First Stream Deck | 0060 | 5 × 3, counted from the right | 72, BMP, turned by 180° | keys side by side |
| Mini | 0063 0090 00b3 00b8 | 3 × 2 | 80, BMP, rows become columns | keys side by side |
| + | 0084 | 4 × 2, 4 dials | 120, JPEG | 800 × 480 |
| + XL | 00c6 | 9 × 4, 6 dials | 112, JPEG, turned left | 1280 × 800 |
| Neo | 009a | 4 × 2, 2 points | 96, JPEG, turned by 180° | 480 × 320 |
| Pedal | 0086 | 3 × 1 | none | none |

- **BMP models:** key picture `02 01`, brightness `05 55 aa d1 01 <0-100>`, logo `0b 63`. They have no command to fill the screen, so Kachel sends black pictures.
- **Strip:** `02 0c`, x u16, y u16, width u16, height u16, last-chunk flag u8, chunk index u16, chunk size u16, 0, data. The + XL takes only the whole strip.
- **Info bar of the Neo:** `02 0b`, 248 × 58, layout of a key picture. The two points follow the keys in the input report.
- **Dials:** input `01 03`, u16 size, then 0 and the state of each, or 1 and the ticks of each (i8).
- **Touch:** input `01 02`, u16 size, then 1 (tap), 2 (hold) or 3 (swipe), 0, x u16, y u16, and for a swipe where it ended.

## Plugin launch

- Arguments: `-port`, `-pluginUUID`, `-registerEvent`, `-info <json>`. The plugin connects to `ws://127.0.0.1:<port>` and sends `{event: <registerEvent>, uuid: <pluginUUID>}`.
- Node flags: `--enable-source-maps --no-global-search-paths`. `Nodejs.Debug` maps to `--inspect` or `--inspect-brk`.
- `-info`: `application{font,language,platform,platformVersion,version}`, `colors{buttonMouseOverBackgroundColor,buttonPressedBackgroundColor,buttonPressedBorderColor,buttonPressedTextColor,highlightColor}`, `devicePixelRatio`, `devices[]{id,name,size{columns,rows},type}` (XL is type 2), `plugin{uuid,version}`.
- Settings page: call `connectElgatoStreamDeckSocket(port, uuid, event, info, actionInfo)` with string arguments; the page then registers the same way. The reference page doesn't document the shape of `actionInfo`; confirm it from the SDK source.

## Manifest

- **Top level:** `UUID, Name, Version, Author, Description, Icon, Category, CategoryIcon, CodePath, CodePathWin, CodePathMac, Nodejs{Version,Debug}, OS[], Software.MinimumVersion, SDKVersion (2|3), PropertyInspectorPath, DefaultWindowSize, Profiles[], ApplicationsToMonitor, Actions[]`. OpenDeck also uses `CodePathLin` and `CodePaths` for Linux binaries; support both.
- **Action:** `UUID, Name, Icon, Tooltip, States[], Controllers[], Encoder, PropertyInspectorPath, UserTitleEnabled, DisableAutomaticStates, VisibleInActionsList, SupportedInMultiActions, OS`.
- **State:** `Image, Name, Title, ShowTitle, TitleAlignment, TitleColor, FontFamily, FontSize, FontStyle, FontUnderline, MultiActionImage`.

## App to plugin

Action events carry `action, context, device, payload`.

- `willAppear`, `willDisappear`, `keyDown`, `keyUp`, `didReceiveSettings`: payload `controller, coordinates, isInMultiAction, settings, state?`
- `didReceiveResources`: the same plus `resources`. From 7.1, other action events also carry `resources`.
- `titleParametersDidChange`: adds `title, titleParameters{fontFamily,fontSize,fontStyle,fontUnderline,showTitle,titleAlignment,titleColor}`
- `didReceiveGlobalSettings`: `payload.settings`
- `sendToPlugin`; `propertyInspectorDidAppear` / `DidDisappear`
- `deviceDidConnect`, `deviceDidChange` (`deviceInfo{name,size,type}`), `deviceDidDisconnect`
- `didReceiveDeepLink` (`payload.url`), `systemDidWakeUp`
- `applicationDidLaunch`, `applicationDidTerminate` (`payload.application`), for the names in `ApplicationsToMonitor`
- `dialDown`, `dialUp`, `dialRotate` (`ticks, pressed`), `touchTap` (`tapPos, hold`)

## Plugin to app

- `setSettings`, `getSettings`, `setGlobalSettings`, `getGlobalSettings`, `setResources`, `getResources`. The getters take an optional `id`, returned in the reply.
- `setImage{image?,state?,target?}`, `setTitle{title?,state?,target?}`, `setState{state}`, `showAlert`, `showOk`
- `sendToPropertyInspector`, `switchToProfile{profile?,page?}`, `openUrl{url}`, `logMessage{message}`
- `setFeedback{<item>: value}`, `setFeedbackLayout{layout}`, `setTriggerDescription{rotate?,push?,touch?,longTouch?}`

## Settings page

- **Receives:** `didReceiveSettings`, `didReceiveGlobalSettings`, `didReceiveResources`, `sendToPropertyInspector`.
- **Sends:** the settings and resources getters/setters, `sendToPlugin`, `openUrl`.
- `getSecrets` is not on the pages read. Check the SDK source before deciding on it.

## Confirmed by experiment (step 1)

Tested with Elgato's own sample plugins (`hello-world`, `cat-keys`, `product-viewer`) on Node 26.

- **Working directory:** the Node SDK reads `manifest.json` and the translation files from it, writes logs to `logs/` in it, and derives the log name from the `.sdPlugin` folder name. Plugins must start in their own folder, and that folder must be writable.
- **`application.version`** is compared by the SDK, which refuses features if it is too low (for example 6.5 for deep links and profile pages). We send `7.1.0.0`.
- **`application.platform`:** the SDK in `hello-world` doesn't read it. OpenDeck sends `linux` for native plugins; we do the same.
- **`actionInfo`** has the shape of a `didReceiveSettings` event: `action, context, device, payload{settings, coordinates, controller, …}`.
- **Settings pages send their registration ID as `context`.** `sdpi-components` accepts a `getSettings` reply only if `action`, `context` and `device` equal those in `actionInfo`. Registering the page with the action's context ID satisfies both.
- **Loading pages from `file://` is enough**, with `localContentCanAccessRemoteUrls` and `localContentCanAccessFileUrls` on. ES modules, `fetch`, XHR, `localStorage`, remote scripts and `window.open` all behaved the same as from a localhost server, so the app doesn't need a web server.
- **Don't trust image MIME types.** `cat-keys` sends JPEG data labelled `image/png`; detect the format from the content.
- **`Nodejs.Debug` is ignored on purpose.** Published plugins leave it enabled, which would open a debugger port for each of them.
- **XL images:** the user confirmed the picture on the hardware: upright, key 0 top left, 7 top right, 24 bottom left, 31 bottom right.
- **XL key presses:** confirmed by the user in a terminal with `spike_hid`. (Two earlier recorded checks had captured no input reports, so watch the log for `key` lines when testing the app.)

## Learned while building the plugin host (step 3)

- **Order on connecting:** `deviceDidConnect` has to arrive before `willAppear`, because Elgato's SDK looks up the deck of a key as soon as the key appears. After a crash or restart the app sends both again.
- **Package format:** files made by Elgato's packing tool have no sizes in their entry headers, only in the index at the end. KDE's `KZip` cannot read them, so the installer uses `libarchive`. `tests/plugins/streamed.streamDeckPlugin` has the same format.
- **Deep links:** the SDK puts `streamdeck://` in front of `payload.url` itself, so the app sends only what follows `streamdeck://plugins/message/<plugin>/`.
- **File pickers:** settings pages expect the full, percent-encoded path of a chosen file in the input's `value` (`C:\fakepath\<path>`). A normal browser hides the folder, so `PluginPages.qml` adds it.
- **`state`** is only part of the payload if the action has more than one state.
- **Keys of others:** a plugin can only read and change keys that show one of its own actions. A settings page can only mean its own key, whatever it sends as `context`.
- **`switchToProfile`** first looks among the profiles in the manifest and adds the one it needs from the plugin, then among those of the user by name.
