// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginbackend.h"

#include "core/convert.h"
#include "pluginhost/pluginhost.h"

#include <KLocalizedString>

using namespace Qt::StringLiterals;
using Bridge::text;

PluginLog::PluginLog(const QString &path)
    : m_path(path)
{
}

QString PluginLog::path() const
{
    return m_path;
}

PluginBackend::PluginBackend(const PluginManifest &manifest, const QDir &dir, PluginHost *host)
    : m_manifest(manifest)
    , m_dir(dir)
    , m_uuid(text(manifest.uuid))
    , m_host(host)
{
}

QString PluginBackend::idFor(const QString &uuid)
{
    return "plugin:"_L1 + uuid;
}

QString PluginBackend::id() const
{
    return idFor(m_manifest.uuid);
}

QString PluginBackend::category() const
{
    return m_manifest.category;
}

QString PluginBackend::categoryIcon() const
{
    return resolveImage(m_manifest.categoryIcon.isEmpty() ? m_manifest.icon : m_manifest.categoryIcon);
}

QList<ActionDefinition> PluginBackend::actions() const
{
    return m_manifest.actions;
}

QString PluginBackend::resolveImage(const QString &image) const
{
    if (image.isEmpty() || image.startsWith("data:"_L1) || image.trimmed().startsWith(u'<')) {
        return image;
    }
    return m_dir.absoluteFilePath(image);
}

bool PluginBackend::hasSettingsPage(const QString &action) const
{
    const ActionDefinition *definition = m_manifest.action(action);
    return definition && !definition->propertyInspector.isEmpty();
}

void PluginBackend::sendKeyEvent(const char *name, const ActionEvent &event)
{
    m_host->core().key_event(m_uuid, name, Convert::event(event));
}

void PluginBackend::appear(const ActionEvent &event)
{
    sendKeyEvent("willAppear", event);
    titleEdited(event);
}

void PluginBackend::disappear(const ActionEvent &event)
{
    sendKeyEvent("willDisappear", event);
}

void PluginBackend::keyDown(const ActionEvent &event)
{
    isDeckApp(event) ? openApp(event) : sendKeyEvent("keyDown", event);
}

void PluginBackend::keyUp(const ActionEvent &event)
{
    if (!isDeckApp(event)) {
        sendKeyEvent("keyUp", event);
    }
}

bool PluginBackend::isDeckApp(const ActionEvent &event) const
{
    const ActionDefinition *definition = m_manifest.action(event.action);
    return definition && definition->opensView;
}

void PluginBackend::openApp(const ActionEvent &event)
{
    // An imported profile can put it where it does not work.
    if (event.inMulti || !event.deck || !event.deck->fitsDeckApps() || !m_host->core().open_app(m_uuid, Convert::event(event), event.deck->viewColumns(), event.deck->viewRows(), event.deck->navigationRight())) {
        Q_EMIT feedbackRequested(event.context, false);
        return;
    }
    // Opens at once, so that there is a way back even if the plugin never answers.
    showApp(event.context, {}, false);
}

void PluginBackend::showApp(const QString &context, const QString &page, bool returns)
{
    const auto convert = [](const rust::Vec<core::AppKey> &wanted) {
        QList<ViewKey> keys;
        for (const core::AppKey &key : wanted) {
            const QString title = text(key.title);
            keys.append({
                .id = text(key.id),
                .image = text(key.image),
                .name = key.name.empty() ? title.simplified() : text(key.name),
                .actsOnPress = key.hold && !key.id.empty(),
                .title = title,
                .longPress = key.long_press && !key.id.empty(),
            });
        }
        return keys;
    };
    const QList<ViewKey> keys = convert(m_host->core().app_keys(text(context)));
    const core::AppPopout popout = m_host->core().app_popout(text(context));
    // Never without a name, or it would be told apart by its first key.
    Q_EMIT viewRequested(context, keys, u'/' + page, returns, {.anchor = popout.anchor, .options = convert(popout.options)});
}

void PluginBackend::viewKeyLongPressed(const QString &context, const QString &key)
{
    m_host->core().app_key_long_pressed(text(context), text(key));
}

void PluginBackend::viewPopoutClosed(const QString &context)
{
    m_host->core().app_popout_closed(text(context));
}

void PluginBackend::viewKeyDown(const QString &context, const QString &key)
{
    m_host->core().app_key_down(text(context), text(key), true);
}

void PluginBackend::viewKeyTapped(const QString &context, const QString &key)
{
    m_host->core().app_key_down(text(context), text(key), false);
}

void PluginBackend::viewKeyUp(const QString &context)
{
    m_host->core().app_key_up(text(context));
}

bool PluginBackend::viewBack(const QString &context)
{
    return m_host->core().app_back(text(context));
}

void PluginBackend::viewClosed(const QString &context)
{
    m_host->core().app_closed(text(context));
}

void PluginBackend::dialTurned(const ActionEvent &event, int ticks, bool pressed)
{
    m_host->core().dial_turned(m_uuid, Convert::event(event), ticks, pressed);
}

void PluginBackend::dialTouched(const ActionEvent &event, bool hold, QPoint position)
{
    m_host->core().dial_touched(m_uuid, Convert::event(event), hold, position.x(), position.y());
}

QJsonObject PluginBackend::dialLayout(const QString &file) const
{
    return Bridge::json(m_host->core().layout(m_uuid, text(file)));
}

void PluginBackend::settingsEdited(const ActionEvent &event)
{
    sendKeyEvent("didReceiveSettings", event);
}

void PluginBackend::titleEdited(const ActionEvent &event)
{
    m_host->core().title_event(m_uuid, Convert::event(event));
}

const PluginManifest &PluginBackend::manifest() const
{
    return m_manifest;
}

const QDir &PluginBackend::dir() const
{
    return m_dir;
}

PluginBackend::Status PluginBackend::status() const
{
    return Status(m_host->core().status(m_uuid));
}

QString PluginBackend::problem() const
{
    switch (m_host->core().problem(m_uuid)) {
    case core::StartProblem::None:
        return {};
    case core::StartProblem::NoNode:
        return i18n("Node.js is not installed. Install the package “nodejs” to use this plugin.");
    case core::StartProblem::KeepsCrashing:
        return i18n("The plugin keeps crashing.");
    case core::StartProblem::Other:
        break;
    }
    return text(m_host->core().problem_detail(m_uuid));
}

PluginLog PluginBackend::log() const
{
    return PluginLog(text(m_host->core().log_path(m_uuid)));
}

void PluginBackend::restart()
{
    m_host->restart(*this);
}
