// Writes every message it gets to received.jsonl. On keyDown, sends the messages listed in the
// setting "send" ("$context" and "$plugin" are filled in), then exits if "exit" is set.
const fs = require("node:fs");
const option = name => process.argv[process.argv.indexOf(name) + 1];
const id = option("-pluginUUID");
const log = entry => fs.appendFileSync("received.jsonl", JSON.stringify(entry) + "\n");

console.log("scripted plugin says hello");
log({ event: "started", info: JSON.parse(option("-info")), pid: process.pid });
const socket = new WebSocket(`ws://127.0.0.1:${option("-port")}`);
const send = message => socket.send(JSON.stringify(message));
socket.onopen = () => send({ event: option("-registerEvent"), uuid: id });
socket.onmessage = ({ data }) => {
    const message = JSON.parse(data);
    log(message);
    if (message.event === "willAppear") {
        send({ event: "setTitle", context: message.context, payload: { title: `run ${process.pid}` } });
    } else if (message.event === "keyDown") {
        const { settings } = message.payload;
        for (const item of settings.send ?? []) {
            send(JSON.parse(JSON.stringify(item).replaceAll("$context", message.context).replaceAll("$plugin", id)));
        }
        if (settings.exit !== undefined) {
            setTimeout(() => process.exit(settings.exit), 20);
        }
    } else if (message.event === "sendToPlugin") {
        send({ event: "sendToPropertyInspector", context: message.context, payload: { echo: message.payload } });
    }
};
