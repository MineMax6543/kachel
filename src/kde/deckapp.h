// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionbackend.h"

#include <utility>

/** Runs on the deck itself: it fills a view with keys, and reacts to them. */
class DeckApp : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    /** Shows the first keys. */
    virtual void start() = 0;
    virtual void press(const QString &key) = 0;
    /** The key that was pressed last is no longer held. Only for keys with ViewKey::actsOnPress. */
    virtual void release()
    {
    }
    /** Forgets the pressed key, because the app is closed. */
    virtual void cancel()
    {
    }
    /** Goes one page back. Returns false on the first one. */
    virtual bool back()
    {
        return false;
    }

Q_SIGNALS:
    void changed(const QList<ViewKey> &keys);
};

/** The deck apps of a backend that are open, by the context of their key. */
class DeckApps
{
public:
    explicit DeckApps(ActionBackend *backend);

    /**
     * Makes an app of type @p App and shows it. A key can come to a deck that is too small, such as
     * with an imported profile. Then it only tells the user that this did not work.
     */
    template<typename App, typename... Arguments>
    void open(const ActionEvent &event, Arguments &&...arguments)
    {
        if (event.deck && !event.deck->fitsDeckApps()) {
            Q_EMIT m_backend->feedbackRequested(event.context, false);
            return;
        }
        show(event.context, new App(std::forward<Arguments>(arguments)...));
    }
    void press(const QString &context, const QString &key);
    void release(const QString &context);
    bool back(const QString &context);
    void close(const QString &context);
    bool isEmpty() const;

private:
    void show(const QString &context, DeckApp *app);

    ActionBackend *const m_backend;
    QHash<QString, DeckApp *> m_open;
};
