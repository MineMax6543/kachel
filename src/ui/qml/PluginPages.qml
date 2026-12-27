// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Dialogs as Dialogs
import QtQuick.Window
import QtWebEngine
import org.kde.kirigami as Kirigami
import org.kachel.ui

/**
 * Shows the settings page a plugin has for the selected key. The only part of the interface that
 * needs a browser, so it is not loaded before such a key is selected.
 */
Item {
    id: root

    /** The key whose page is shown; empty for none. */
    property string context
    property bool ready: false
    property Item current: null
    property var profiles: ({})

    /** Every plugin has its own cookies and storage. */
    function profileFor(plugin: string): var {
        if (!profiles[plugin]) {
            const name = JSON.stringify(plugin);
            // Made from text, because Qt has the first one only since 6.9, and warns about the other one since then.
            if (typeof WebEngineProfilePrototype !== "undefined") {
                profiles[plugin] = Qt.createQmlObject(`import QtWebEngine; WebEngineProfilePrototype { storageName: ${name} }`, root).instance();
            } else {
                profiles[plugin] = Qt.createQmlObject(`import QtWebEngine; WebEngineProfile { storageName: ${name} }`, root);
                profiles[plugin].offTheRecord = false; // only possible once it has a name
            }
        }
        return profiles[plugin];
    }

    // Every key gets a fresh page, because pages expect to be connected only once.
    function show(): void {
        close();
        const page = context.length > 0 ? App.plugins.openPage(context) : {};
        if (page.url) {
            current = pageComponent.createObject(root, {
                context: context,
                script: page.script,
                folder: String(page.url).replace(/[^\/]*$/, ""),
                profile: profileFor(page.plugin)
            });
            current.url = page.url; // once its scripts are in place
        }
    }

    function close(): void {
        if (current) {
            App.plugins.closePage(current.context);
            current.destroy();
            current = null;
        }
    }

    onContextChanged: {
        if (ready) {
            show();
        }
    }
    Component.onCompleted: {
        ready = true;
        show();
    }
    Component.onDestruction: close()

    // Browsers hide the folder of a chosen file, but Elgato's app tells pages the full path in
    // the value of the input field, and they rely on it.
    readonly property string filePathScript: `(() => {
        const original = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value");
        const paths = {};
        Object.defineProperty(window, "kachelChosenFiles", { value: paths });
        Object.defineProperty(HTMLInputElement.prototype, "value", {
            ...original,
            get() {
                const path = this.type === "file" && this.files.length > 0 ? paths[this.files[0].name] : undefined;
                return path ? "C:\\\\fakepath\\\\" + encodeURIComponent(path) : original.get.call(this);
            }
        });
    })()`

    // The usual style sheet paints pages in the colour of Elgato's window, to look like a part of
    // it. They should look like a part of this window instead. Other colours are on purpose.
    readonly property string backgroundScript: `
        for (const element of [document.documentElement, document.body]) {
            if (element && getComputedStyle(element).backgroundColor === "rgb(45, 45, 45)") {
                element.style.backgroundColor = "transparent";
            }
        }`

    // Lets pages look like the app. Those that do not ask for these colors stay as they are.
    readonly property string colorScript: {
        const mix = part => Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, part);
        const dark = Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark;
        const colors = {
            "scheme": dark ? "dark" : "light",
            "background": Kirigami.Theme.backgroundColor,
            "text": Kirigami.Theme.textColor,
            "field": mix(0.07),
            "line": mix(0.25),
            "highlight": Kirigami.Theme.highlightColor
        };
        const rules = Object.entries(colors).map(([name, value]) => `--kachel-${name}: ${value};`).join(" ");
        return `
        (() => {
            globalThis.kachelColors ??= new CSSStyleSheet();
            kachelColors.replaceSync(":root { ${rules} }");
            if (!document.adoptedStyleSheets.includes(kachelColors)) {
                document.adoptedStyleSheets = [...document.adoptedStyleSheets, kachelColors];
            }
        })()`;
    }

    Dialogs.FileDialog {
        id: fileDialog

        property var request: null
        property WebEngineView view: null

        function ask(view: WebEngineView, request: var): void {
            const patterns = request.acceptedMimeTypes.filter(type => type.startsWith(".")).map(type => "*" + type);
            nameFilters = patterns.length > 0 ? [i18n("Suitable files (%1)", patterns.join(" ")), i18n("All files (%1)", "*")] : [];
            fileMode = request.mode === FileDialogRequest.FileModeOpenMultiple ? Dialogs.FileDialog.OpenFiles : Dialogs.FileDialog.OpenFile;
            fileDialog.view = view;
            fileDialog.request = request;
            open();
        }

        onAccepted: {
            const chosen = request;
            const files = selectedFiles.map(file => decodeURIComponent(String(file).replace(/^file:\/\//, "")));
            const known = Object.fromEntries(files.map(file => [file.replace(/.*\//, ""), file]));
            view.runJavaScript(`Object.assign(kachelChosenFiles, ${JSON.stringify(known)})`, () => chosen.dialogAccept(files));
        }
        onRejected: request.dialogReject()
    }

    component Browser: WebEngineView {
        id: browser

        settings.localContentCanAccessRemoteUrls: true
        settings.localContentCanAccessFileUrls: true
        settings.javascriptCanOpenWindows: true
        // Pages are written for the dark window of Elgato's app.
        backgroundColor: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark ? Kirigami.Theme.backgroundColor : "#2d2d2d"

        // Qt 6.8 crashes if they are set any earlier.
        Component.onCompleted: {
            userScripts.collection = [
                {
                    name: "file paths",
                    sourceCode: root.filePathScript,
                    injectionPoint: WebEngineScript.DocumentCreation,
                    worldId: WebEngineScript.MainWorld,
                    runsOnSubFrames: true
                },
                {
                    name: "colors",
                    sourceCode: root.colorScript,
                    injectionPoint: WebEngineScript.DocumentCreation,
                    worldId: WebEngineScript.MainWorld
                },
                {
                    name: "background",
                    sourceCode: root.backgroundScript,
                    injectionPoint: WebEngineScript.DocumentReady,
                    worldId: WebEngineScript.ApplicationWorld
                }
            ];
        }

        Connections {
            target: root

            function onColorScriptChanged(): void {
                browser.runJavaScript(root.colorScript);
            }
        }

        // They may have changed after the page was made, but before it had loaded.
        onLoadingChanged: info => {
            if (info.status === WebEngineView.LoadSucceededStatus) {
                runJavaScript(root.colorScript);
            }
        }
        onFileDialogRequested: request => {
            if (request.mode === FileDialogRequest.FileModeOpen || request.mode === FileDialogRequest.FileModeOpenMultiple) {
                request.accepted = true;
                fileDialog.ask(browser, request);
            }
        }
        onNewWindowRequested: request => {
            if (/^(https?|mailto):/.test(request.requestedUrl)) {
                App.plugins.openExternally(request.requestedUrl);
            } else {
                const window = windowComponent.createObject(root, {
                    profile: browser.profile
                });
                request.openIn(window.view);
                window.show();
            }
        }
        onNavigationRequested: request => {
            if (request.isMainFrame && /^(https?|mailto):/.test(request.url)) {
                request.reject();
                App.plugins.openExternally(request.url);
            }
        }
        onContextMenuRequested: request => request.accepted = true
        onJavaScriptConsoleMessage: (level, message, line, source) => console.debug(`${String(source).replace(/.*\//, "")}:${line}: ${message}`)
    }

    Component {
        id: pageComponent

        Browser {
            id: page

            required property string context
            required property string script
            required property string folder

            objectName: "pluginPage"
            anchors.fill: parent
            onLoadingChanged: info => {
                if (info.status === WebEngineView.LoadSucceededStatus) {
                    page.runJavaScript(page.script);
                }
            }
        }
    }

    Component {
        id: windowComponent

        Window {
            id: popup

            property alias view: popupView
            property alias profile: popupView.profile

            title: popupView.title
            width: Kirigami.Units.gridUnit * 36
            height: Kirigami.Units.gridUnit * 36
            color: popupView.backgroundColor
            onClosing: destroy()

            Browser {
                id: popupView

                anchors.fill: parent
                onWindowCloseRequested: popup.close()
            }
        }
    }
}
