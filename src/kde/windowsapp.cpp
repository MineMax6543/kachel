// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/windowsapp.h"

#include "kde/keyart.h"

#include <KLocalizedString>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{
/** Many titles end with the name of the app, which the icon already tells. */
QString withoutApp(const QString &title, const QString &app)
{
    for (const QString &dash : {u" — "_s, u" – "_s, u" - "_s}) {
        const qsizetype at = title.lastIndexOf(dash);
        if (const QString end = title.sliced(at < 0 ? 0 : at + dash.size()); at > 0 && !app.isEmpty() && (end.contains(app, Qt::CaseInsensitive) || app.contains(end, Qt::CaseInsensitive))) {
            return title.first(at);
        }
    }
    return title;
}
}

WindowsApp::WindowsApp(WindowList *windows, QObject *parent)
    : DeckApp(parent)
    , m_windows(windows)
{
}

void WindowsApp::start()
{
    connect(m_windows, &WindowList::changed, this, &WindowsApp::publish);
    publish();
}

void WindowsApp::publish()
{
    QList<ViewKey> keys;
    for (const WindowList::Window &window : m_windows->windows()) {
        keys.append(draw(window));
    }
    if (keys.isEmpty()) {
        const QString text = m_windows->isKnown() ? i18nc("on a key", "No windows")
            : DesktopLink::isGnome() && !DesktopLink::isX11() ? i18nc("on a key: something is missing, which the settings of Kachel help with", "See settings")
                                                              : i18nc("on a key, while something loads", "Windows…");
        keys.append({u"none"_s, KeyArt::key(KeyArt::line(text, 53, 15)), text});
    }
    Q_EMIT changed(keys);
}

ViewKey WindowsApp::draw(const WindowList::Window &window)
{
    InstalledApps::Info &app = m_known[window.app + u'\n' + window.windowClass];
    if (app.id.isEmpty()) {
        const QStringList ids = InstalledApps::idsForWindow(window.app, window.windowClass);
        for (const QString &id : ids) {
            app = InstalledApps::find(id);
            if (!app.icon.isEmpty()) {
                break;
            }
        }
    }
    const QString name = app.name.isEmpty() ? window.windowClass : app.name;
    const QString title = window.title.isEmpty() ? name : withoutApp(window.title, name);
    QString content = KeyArt::picture(KeyArt::iconData(app.icon, u"tabler-app-window"_s), 6, 44) + KeyArt::line(title, 68, 14, true)
        + KeyArt::line(window.desktop.isEmpty() ? name : window.desktop, 86, 12);
    if (window.minimized) {
        content = u"<g opacity=\"0.45\">"_s + content + u"</g>"_s;
    }
    return {window.id, KeyArt::key(content, u"#3daee9"_s, window.active ? 0.45 : 0), window.minimized ? i18nc("a window", "%1, minimized", title) : title};
}

void WindowsApp::press(const QString &key)
{
    const auto &windows = m_windows->windows();
    const auto window = std::ranges::find(windows, key, &WindowList::Window::id);
    if (window != windows.end()) {
        window->active ? m_windows->toggleMinimized(key) : m_windows->activate(key);
    }
}
