// SPDX-License-Identifier: GPL-3.0-or-later
// GNOME does not tell apps about each other's windows. This does, for Kachel, and only that.
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';
import Shell from 'gi://Shell';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const Interface = `
<node>
  <interface name="org.kachel.Shell">
    <method name="Describe"><arg type="s" direction="out"/></method>
    <method name="Activate"><arg type="s" direction="in"/></method>
    <method name="Minimize"><arg type="s" direction="in"/></method>
    <method name="SwitchWorkspace"><arg type="i" direction="in"/></method>
    <method name="StepWorkspace"><arg type="i" direction="in"/></method>
    <signal name="Changed"/>
  </interface>
</node>`;

const Delay = 50; // ms. Some titles change all the time.

export default class KachelExtension extends Extension {
    enable() {
        this._windows = new Map();
        this._tracker = Shell.WindowTracker.get_default();
        this._manager = global.workspace_manager;
        this._object = Gio.DBusExportedObject.wrapJSObject(Interface, this);
        this._object.export(Gio.DBus.session, '/org/kachel/Shell');

        const later = () => this._later();
        global.display.connectObject(
            'window-created', (_display, window) => this._follow(window),
            'notify::focus-window', later, this);
        this._manager.connectObject('notify::n-workspaces', later, 'active-workspace-changed', later, this);
        for (const actor of global.get_window_actors())
            this._follow(actor.meta_window);
        this._object.emit_signal('Changed', null);
    }

    disable() {
        if (this._timer)
            GLib.source_remove(this._timer);
        this._timer = null;
        global.display.disconnectObject(this);
        this._manager.disconnectObject(this);
        for (const window of this._windows.keys())
            window.disconnectObject(this);
        this._windows = null;
        this._object.emit_signal('Changed', null);
        this._object.flush();
        this._object.unexport();
        this._object = null;
        this._tracker = null;
        this._manager = null;
    }

    _follow(window) {
        if (this._windows.has(window))
            return;
        this._windows.set(window, true);
        const later = () => this._later();
        window.connectObject(
            'notify::title', later,
            'notify::wm-class', later,
            'notify::gtk-application-id', later,
            'notify::minimized', later,
            'notify::skip-taskbar', later,
            'workspace-changed', later,
            'unmanaged', () => {
                this._windows.delete(window);
                this._later();
            }, this);
        this._later();
    }

    _later() {
        this._timer ??= GLib.timeout_add(GLib.PRIORITY_DEFAULT, Delay, () => {
            this._timer = null;
            this._object.emit_signal('Changed', null);
            return GLib.SOURCE_REMOVE;
        });
    }

    _find(id) {
        return [...this._windows.keys()].find(window => String(window.get_id()) === id);
    }

    /** The name of its desktop file. GNOME makes up another one for windows without. */
    _app(window) {
        const id = this._tracker.get_window_app(window)?.get_id() ?? '';
        return id.endsWith('.desktop') ? id : '';
    }

    // What Kachel calls

    Describe() {
        const usual = [Meta.WindowType.NORMAL, Meta.WindowType.DIALOG, Meta.WindowType.MODAL_DIALOG];
        const several = this._manager.n_workspaces > 1;
        const windows = [...this._windows.keys()]
            .filter(window => !window.skip_taskbar && usual.includes(window.get_window_type()))
            .sort((a, b) => a.get_stable_sequence() - b.get_stable_sequence());
        return JSON.stringify({
            workspaces: Array.from({length: this._manager.n_workspaces}, (_, i) => Meta.prefs_get_workspace_name(i)),
            windows: windows.map(window => ({
                id: String(window.get_id()),
                title: window.get_title() ?? '',
                app: this._app(window),
                windowClass: window.get_wm_class() ?? '',
                workspace: several && !window.is_on_all_workspaces() ? window.get_workspace()?.index() ?? -1 : -1,
                active: window === global.display.focus_window,
                minimized: window.minimized,
            })),
        });
    }

    Activate(id) {
        const window = this._find(id);
        if (window)
            window.get_workspace().activate_with_focus(window, global.get_current_time());
    }

    Minimize(id) {
        this._find(id)?.minimize();
    }

    SwitchWorkspace(number) {
        this._manager.get_workspace_by_index(number)?.activate(global.get_current_time());
    }

    StepWorkspace(by) {
        const count = this._manager.n_workspaces;
        this.SwitchWorkspace(((this._manager.get_active_workspace_index() + by) % count + count) % count);
    }
}
