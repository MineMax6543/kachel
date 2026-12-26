// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/deckapp.h"

DeckApps::DeckApps(ActionBackend *backend)
    : m_backend(backend)
{
}

void DeckApps::show(const QString &context, DeckApp *app)
{
    close(context);
    app->setParent(m_backend);
    m_open.insert(context, app);
    QObject::connect(app, &DeckApp::changed, m_backend, [backend = m_backend, context](const QList<ViewKey> &keys) {
        Q_EMIT backend->viewRequested(context, keys);
    });
    app->start();
}

void DeckApps::press(const QString &context, const QString &key)
{
    if (DeckApp *app = m_open.value(context)) {
        app->press(key);
    }
}

void DeckApps::release(const QString &context)
{
    if (DeckApp *app = m_open.value(context)) {
        app->release();
    }
}

bool DeckApps::back(const QString &context)
{
    DeckApp *app = m_open.value(context);
    return app && app->back();
}

void DeckApps::close(const QString &context)
{
    if (DeckApp *app = m_open.take(context)) {
        app->cancel();
        app->disconnect(m_backend);
        app->deleteLater(); // may be what led here
    }
}

bool DeckApps::isEmpty() const
{
    return m_open.isEmpty();
}
