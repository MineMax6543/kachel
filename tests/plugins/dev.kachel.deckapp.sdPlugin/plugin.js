// Writes every message it gets to received.jsonl. On keyDown, sends the messages listed in the
// setting "send" ("$context" and "$plugin" are filled in), then exits if "exit" is set. Its deck
// app does the same for the messages in the settings "open", "back" and those named like a key.
const fs = require("node:fs");
const option = name => process.argv[process.argv.indexOf(name) + 1];
const id = option("-pluginUUID");
const apps = {};
const log = entry => fs.appendFileSync("received.jsonl", JSON.stringify(entry) + "\n");


log({ event: "started", info: JSON.parse(option("-info")), pid: process.pid });
const socket = new WebSocket(`ws://127.0.0.1:${option("-port")}`);
const send = message => socket.send(JSON.stringify(message));
const sendAll = (list, context) => {
    for (const item of list ?? []) {
        send(JSON.parse(JSON.stringify(item).replaceAll("$context", context).replaceAll("$plugin", id)));
    }
};
socket.onopen = () => send({ event: option("-registerEvent"), uuid: id });
socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    log(message);
    if (message.event === "willAppear") {
        send({ event: "setTitle", context: message.context, payload: { title: `run ${process.pid}` } });
    } else if (message.event === "keyDown") {
        const { settings } = message.payload;
        sendAll(settings.send, message.context);
        if (settings.exit !== undefined) {
            setTimeout(() => process.exit(settings.exit), 20);
        }
    } else if (message.event === "deckAppDidOpen") {
        apps[message.context] = message.payload.settings;
        sendAll(apps[message.context].open, message.context);
    } else if (message.event === "deckAppDidGoBack") {
        sendAll(apps[message.context].back, message.context);
    } else if (message.event === "deckAppKeyTap") {
        if (message.payload.key === "exit") {
            process.exit(1);
        }
        sendAll(apps[message.context][message.payload.key], message.context);
    } else if (message.event === "deckAppKeyLongPress") {
        sendAll(apps[message.context][`long ${message.payload.key}`], message.context);
    } else if (message.event === "sendToPlugin") {
        send({ event: "sendToPropertyInspector", context: message.context, payload: { echo: message.payload } });
    }
};
