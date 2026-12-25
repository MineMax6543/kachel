// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/actionregistry.h"

#include <algorithm>

ActionRegistry::ActionRegistry(QObject *parent)
    : QObject(parent)
{
}

ActionRegistry::~ActionRegistry() = default;

ActionBackend *ActionRegistry::add(std::unique_ptr<ActionBackend> backend)
{
    ActionBackend *added = backend.get();
    m_backends.push_back(std::move(backend));
    connect(added, &ActionBackend::actionsChanged, this, &ActionRegistry::rebuild);
    Q_EMIT backendAdded(added);
    rebuild();
    return added;
}

void ActionRegistry::remove(const QString &backendId)
{
    const auto it = std::ranges::find_if(m_backends, [&backendId](const auto &backend) {
        return backend->id() == backendId;
    });
    if (it == m_backends.end()) {
        return;
    }
    Q_EMIT backendAboutToBeRemoved(it->get());
    const std::unique_ptr<ActionBackend> removed = std::move(*it);
    m_backends.erase(it);
    rebuild();
}

const ActionRegistry::Entry *ActionRegistry::find(const QString &action) const
{
    const auto it = std::ranges::find_if(m_entries, [&action](const Entry &entry) {
        return entry.definition.uuid.compare(action, Qt::CaseInsensitive) == 0;
    });
    return it == m_entries.end() ? nullptr : &*it;
}

const QList<ActionRegistry::Entry> &ActionRegistry::entries() const
{
    return m_entries;
}

QList<ActionBackend *> ActionRegistry::backends() const
{
    QList<ActionBackend *> backends;
    for (const auto &backend : m_backends) {
        backends.append(backend.get());
    }
    return backends;
}

void ActionRegistry::rebuild()
{
    m_entries.clear();
    for (const auto &backend : m_backends) {
        const auto actions = backend->actions();
        for (const ActionDefinition &definition : actions) {
            m_entries.append({backend.get(), definition});
        }
    }
    Q_EMIT changed();
}
