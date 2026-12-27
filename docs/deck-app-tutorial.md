# Your first deck app

In a few steps, you make a plugin that fills the deck: a list of rooms, and a page for each with a switch for its light. The lights are not real. All details are in the [Deck App standard](deck-apps.md).

You need Kachel, Node.js 22 or newer, and a Stream Deck with at least 5 × 3 keys. Without one, start Kachel with `kachel --virtual-deck`.

## 1. Describe the plugin

Make a folder named `com.example.lights.sdPlugin` with these two files.

`manifest.json`, as for every plugin:

```json
{
    "UUID": "com.example.lights",
    "Name": "Lights",
    "Version": "1.0.0.0",
    "Author": "Me",
    "Description": "Switches lights that do not exist",
    "Icon": "key",
    "CodePath": "plugin.js",
    "Actions": [
        { "UUID": "com.example.lights.rooms", "Name": "Rooms", "Icon": "key", "States": [{ "Image": "key" }] }
    ]
}
```

`deck-apps.json`, which makes the action a deck app:

```json
{ "version": 1, "actions": ["com.example.lights.rooms"] }
```

Add a picture for the key as `key.svg`:

```xml
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 96"><circle cx="48" cy="48" r="26" fill="#f6c945"/></svg>
```

## 2. Connect

Begin `plugin.js` with the connection. This part is the same in every plugin.

```js
const option = name => process.argv[process.argv.indexOf(name) + 1];
const socket = new WebSocket(`ws://127.0.0.1:${option("-port")}`);
const send = message => socket.send(JSON.stringify(message));

socket.onopen = () => send({ event: option("-registerEvent"), uuid: option("-pluginUUID") });
socket.onclose = () => process.exit();
```

## 3. Show the first page

The lights, and a function that puts the rooms on the deck:

```js
const lights = { Kitchen: true, Office: false, Bedroom: false };

function showRooms(context) {
    const keys = Object.entries(lights).map(([room, on]) => ({
        id: room,
        title: `${room}\n${on ? "on" : "off"}`,
    }));
    send({ event: "setDeckApp", context, payload: { page: "rooms", keys } });
}
```

You do not have to think about the size of the deck. With 40 rooms, Kachel adds keys to scroll.

## 4. Add a page for a room

`back` tells Kachel that there is a page to return to. `null` leaves a key empty.

```js
function showRoom(context, room) {
    const keys = [
        { title: room },
        null,
        { id: `switch:${room}`, title: lights[room] ? "Turn off" : "Turn on" },
    ];
    send({ event: "setDeckApp", context, payload: { page: `room:${room}`, back: true, keys } });
}
```

The first key has no `id`, so it is only a label.

## 5. React

```js
socket.onmessage = ({ data }) => {
    const { event, context, payload } = JSON.parse(data);
    if (event === "deckAppDidOpen" || event === "deckAppDidGoBack") {
        showRooms(context);
    } else if (event === "deckAppKeyTap" && payload.key.startsWith("switch:")) {
        const room = payload.key.slice("switch:".length);
        lights[room] = !lights[room];
        showRoom(context, room);
    } else if (event === "deckAppKeyTap") {
        showRoom(context, payload.key);
    }
};
```

## 6. Try it

1. Quit Kachel from the system tray or in **Settings → General**, and link your folder into its plugin folder:

   ```sh
   mkdir -p ~/.local/share/kachel/plugins
   ln -s "$PWD/com.example.lights.sdPlugin" ~/.local/share/kachel/plugins/
   ```

2. Start Kachel and drag **Lights → Rooms** onto a key. It carries the tag **Deck App**.
3. Press the key on the deck, or right-click it in the window and choose **Show on Deck**.

After changing `plugin.js`, press **Settings → Plugins → Restart Plugin**. If something does not work, look at **Show Log** there: Kachel writes down mistakes in `deck-apps.json` and every command that it had to ignore.

## 7. Share it

Plugins with deck apps are shared as `.kachelPlugin` files. Pack the folder:

```sh
bsdtar --format zip -cf lights.kachelPlugin com.example.lights.sdPlugin
```

Others drop this file onto Kachel's window. Kachel refuses it as `.streamDeckPlugin`, because Elgato's app cannot show deck apps.

## Next

- [Score Board](https://github.com/MineMax6543/kachel/tree/main/examples/dev.kachel.scores.sdPlugin) is a complete example with pictures, saved settings, a settings page and a key to hold.
- The [design rules](deck-apps.md#design-rules) help to make an app that feels right.
- [Writing plugins](plugins.md) covers everything else, such as settings pages and [sharing your plugin](plugins.md#package-and-share).
