// A complete deck app without any dependencies. Needs Node.js 22 or newer for the built-in WebSocket.
// The first page has a key for each player. Pressing one leads to a page to change the points.
const option = name => process.argv[process.argv.indexOf(name) + 1];
const socket = new WebSocket(`ws://127.0.0.1:${option("-port")}`);
const send = message => socket.send(JSON.stringify(message));

const Home = "players";
const apps = new Map(); // what is open, by context

// A picture with one or two lines of text. Names can contain anything, so they are escaped.
function tile(color, text, small = "") {
    const escape = text => String(text).replace(/[&<>]/g, character => `&#${character.charCodeAt(0)};`);
    const line = (text, y, size) => `<text x="36" y="${y}" font-size="${size}">${escape(text)}</text>`;
    const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 72 72">
        <rect x="4" y="4" width="64" height="64" rx="10" fill="${color}"/>
        <g fill="#fff" font-family="sans-serif" text-anchor="middle">${small ? line(small, 24, 13) + line(text, 54, 26) : line(text, 45, 26)}</g>
    </svg>`;
    return `data:image/svg+xml,${encodeURIComponent(svg)}`;
}

function playersIn(settings) {
    const names = String(settings.names ?? "").split(",").map(name => name.trim()).filter(Boolean);
    const points = settings.points ?? {};
    return (names.length ? names : ["Red", "Green", "Blue", "Yellow"]).map(name => ({ name, points: points[name] ?? 0 }));
}

function showPlayers(context, { players }) {
    const keys = players.map(({ name, points }, index) => ({
        id: `player:${index}`,
        name: `${name}, ${points} points`,
        image: tile("#2d4a73", points, name),
    }));
    // "back" is missing, so going back closes the app.
    send({ event: "setDeckApp", context, payload: { page: Home, keys } });
}

function showPlayer(context, { players, player, size }) {
    const { name, points } = players[player];
    const keys = [
        { title: `${name}\n${points}` }, // without an ID, it cannot be pressed
        { id: "add:1", name: "Add 1 point", image: tile("#2b6b45", "+1") },
        { id: "add:5", name: "Add 5 points", image: tile("#2b6b45", "+5") },
        { id: "add:-1", name: "Take 1 point away", image: tile("#7a4a1f", "−1") },
    ];
    while (keys.length < size.columns) {
        keys.push(null); // stays empty, so that the next key begins a row
    }
    keys.push({ id: "reset", name: "Hold to reset", image: tile("#7d2b2b", "0", "Hold"), hold: true });
    send({ event: "setDeckApp", context, payload: { page: `player:${player}`, back: true, keys } });
}

function show(context) {
    const app = apps.get(context);
    app.player === undefined ? showPlayers(context, app) : showPlayer(context, app);
}

function setPoints(context, points) {
    const app = apps.get(context);
    if (app?.player === undefined) {
        return; // left in the meantime
    }
    app.players[app.player].points = points;
    const all = Object.fromEntries(app.players.map(({ name, points }) => [name, points]));
    app.settings = { ...app.settings, points: { ...app.settings.points, ...all } };
    send({ event: "setSettings", context, payload: app.settings });
    show(context);
}

const handlers = {
    deckAppDidOpen({ context, payload: { settings, size } }) {
        apps.set(context, { settings, size, players: playersIn(settings) });
        show(context);
    },
    deckAppDidClose({ context }) {
        clearTimeout(apps.get(context)?.reset);
        apps.delete(context);
    },
    deckAppDidGoBack({ context }) {
        delete apps.get(context).player;
        show(context);
    },
    deckAppKeyTap({ context, payload: { key } }) {
        const app = apps.get(context);
        const [what, value] = key.split(":");
        if (what === "player" && app.players[value]) { // the names may just have changed
            app.player = Number(value);
            show(context);
        } else if (what === "add") {
            setPoints(context, app.players[app.player].points + Number(value));
        }
    },
    deckAppKeyDown({ context }) {
        apps.get(context).reset = setTimeout(() => setPoints(context, 0), 1000);
    },
    deckAppKeyUp({ context }) {
        clearTimeout(apps.get(context).reset);
    },
    didReceiveSettings({ context, payload: { settings } }) {
        const app = apps.get(context);
        if (app) {
            Object.assign(app, { settings, players: playersIn(settings), player: undefined });
            show(context);
        }
    },
    // Only comes from apps that do not know deck apps.
    keyDown({ context }) {
        send({ event: "showAlert", context });
    },
};

socket.onopen = () => send({ event: option("-registerEvent"), uuid: option("-pluginUUID") });
socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    // Whoever is gone in the meantime needs no answer.
    if (message.event === "deckAppDidOpen" || !message.event.startsWith("deckApp") || apps.has(message.context)) {
        handlers[message.event]?.(message);
    }
};
socket.onclose = () => process.exit();
