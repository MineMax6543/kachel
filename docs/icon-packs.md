# Icon packs

Kachel reads the icon packs made for Elgato's app, as long as they are not encrypted. [Elgato describes the format](https://docs.elgato.com/stream-deck/icons/api); this page says what Kachel makes of it.

A pack is a zip file ending in `.streamDeckIconPack` with exactly one folder:

```
com.example.weather.sdIconPack/
├── manifest.json
├── icons.json
├── icon.svg
├── license.txt
└── icons/
    ├── sun.svg
    └── rain.gif
```

**`manifest.json`:** `Name`, `Author` and `Version` are shown. Everything else is optional and ignored.

**`icons.json`:** a list of icons. Icons whose file is missing are left out.

```json
[
    { "path": "sun.svg", "name": "Sun", "tags": ["weather", "clear"] }
]
```

| Field | Meaning |
|---|---|
| `path` | File in `icons/`. Upper and lower case do not matter |
| `name` | Shown below the icon. The name of the file is used if it is missing |
| `tags` | More words to find it by |

Without a usable `icons.json`, Kachel shows every picture in `icons/`.

- **Pictures** can be SVG, PNG, JPEG, GIF or WebP, up to 32 MiB each. Animated GIFs play on the deck, but not in the list.
- **The name of the folder** tells packs apart. A pack with the same name replaces the one that is there.
- **Nothing is unpacked.** The file is copied to `~/.local/share/kachel/iconpacks/`, and an icon only when a key uses it. So keys keep their icons when you remove a pack.

`tools/tabler-icons.py` makes the pack that comes with Kachel, and is an example of how to build one.
