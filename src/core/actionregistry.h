// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <memory>
#include <vector>

/** Knows all actions and who provides them. */
class ActionRegistry : public QObject
{
    Q_OBJECT
public:
    struct Entry {
        ActionBackend *backend = nullptr;
        ActionDefinition definition;
    };

    explicit ActionRegistry(QObject *parent = nullptr);
    ~ActionRegistry() override;

    ActionBackend *add(std::unique_ptr<ActionBackend> backend);
    void remove(const QString &backendId);
    /** Returns nullptr if no backend provides the action, for example after removing a plugin. */
    const Entry *find(const QString &action) const;
    const QList<Entry> &entries() const;
    QList<ActionBackend *> backends() const;

Q_SIGNALS:
    void changed();
    void backendAdded(ActionBackend *backend);
    void backendAboutToBeRemoved(ActionBackend *backend);

private:
    void rebuild();

    std::vector<std::unique_ptr<ActionBackend>> m_backends;
    QList<Entry> m_entries;
};
