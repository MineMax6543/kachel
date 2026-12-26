// A complete plugin without any dependencies. Needs Node.js 22 or newer for the built-in WebSocket.
const option = name => process.argv[process.argv.indexOf(name) + 1];
const socket = new WebSocket(`ws://127.0.0.1:${option("-port")}`);
const send = message => socket.send(JSON.stringify(message));

const show = (context, settings) =>
    send({ event: "setTitle", context, payload: { title: String(settings.count ?? 0) } });

// The first message has to be the registration.
socket.onopen = () => send({ event: option("-registerEvent"), uuid: option("-pluginUUID") });

socket.onmessage = ({ data }) => {
    const { event, context, payload } = JSON.parse(data);
    if (event === "willAppear" || event === "didReceiveSettings") {
        show(context, payload.settings);
    } else if (event === "keyDown") {
        const { count = 0, step = 1 } = payload.settings;
        const settings = { ...payload.settings, count: count + step };
        send({ event: "setSettings", context, payload: settings });
        show(context, settings);
        console.log(`Counted to ${settings.count}`); // goes to the log of the plugin
    }
};
socket.onclose = () => process.exit();
