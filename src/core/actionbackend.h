// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actiondefinition.h"
#include "core/profile.h"

#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QUrl>

/** What actions may do to the deck they are on. */
class DeckNavigator
{
public:
    virtual ~DeckNavigator() = default;

    virtual void openFolder(const QString &page) = 0;
    virtual void leaveFolder() = 0;
    /** Moves by @p offset normal pages and wraps around. */
    virtual void turnPage(int offset) = 0;
    /** Pages are counted from 1. Returns false if there is no such page. */
    virtual bool showPage(int number) = 0;
    virtual bool switchProfile(const QString &profile) = 0;
    /** Until the next key press, as if nobody had used the deck for a while. */
    virtual void sleep() = 0;
    /** How many keys are next to each other. */
    virtual int columns() const = 0;
    virtual int brightness() const = 0;
    virtual void setBrightness(int percent) = 0;
};

struct ActionEvent {
    QString context;
    QString action;
    QString device;
    bool isDial = false; ///< on a dial, which is number `column`
    int column = 0;
    int row = 0;
    int state = 0;
    QJsonObject settings;
    QJsonObject resources; ///< files the action refers to, by a name of its choice
    QString title; ///< as typed by the user, may be empty
    TitleStyle style;
    bool inMulti = false; ///< a step of a multi-action, with the state that the user wants
    DeckNavigator *deck = nullptr; ///< valid only during the call
};

/** One key of a view, which an action fills by itself. Without an ID, it is empty. */
struct ViewKey {
    QString id;
    QString image; ///< an ImageLoader reference
    QString name; ///< for those who cannot see the picture

    bool operator==(const ViewKey &) const = default;
};

/**
 * A source of actions: either built into the app or a plugin. Key events come in through the
 * virtual functions; everything an action wants to show or change goes out through signals.
 */
class ActionBackend : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;
    virtual QString category() const = 0;
    /** An ImageLoader reference, or an empty string. */
    virtual QString categoryIcon() const
    {
        return {};
    }
    virtual QList<ActionDefinition> actions() const = 0;
    /** Turns an image named in an action definition into an ImageLoader reference. */
    virtual QString resolveImage(const QString &image) const
    {
        return image;
    }
    /** A QML component for the settings of an action, or an empty URL. */
    virtual QUrl settingsComponent(const QString &action) const
    {
        Q_UNUSED(action)
        return {};
    }
    /** Whether the settings of an action are edited on a web page instead. */
    virtual bool hasSettingsPage(const QString &action) const
    {
        Q_UNUSED(action)
        return false;
    }

    virtual void appear(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    virtual void disappear(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    virtual void keyDown(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    virtual void keyUp(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    /** The dial was turned by @p ticks, clockwise if above 0. Pressing it comes as keyDown(). */
    virtual void dialTurned(const ActionEvent &event, int ticks, bool pressed)
    {
        Q_UNUSED(event)
        Q_UNUSED(ticks)
        Q_UNUSED(pressed)
    }
    /** The strip above the dial was touched. Its part for this dial has 200 × 100 pixels. */
    virtual void dialTouched(const ActionEvent &event, bool hold, QPoint position)
    {
        Q_UNUSED(event)
        Q_UNUSED(hold)
        Q_UNUSED(position)
    }
    /** The layout of a strip in a file that an action names, see DialStrip. */
    virtual QJsonObject dialLayout(const QString &file) const
    {
        Q_UNUSED(file)
        return {};
    }
    /** The user changed the settings in the editor. */
    virtual void settingsEdited(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    /** The user changed the title or how it looks. */
    virtual void titleEdited(const ActionEvent &event)
    {
        Q_UNUSED(event)
    }
    /** The brightness of a deck changed, whoever did it. */
    virtual void brightnessChanged(const QString &device, int percent)
    {
        Q_UNUSED(device)
        Q_UNUSED(percent)
    }
    /** The user pressed a key of the view that belongs to the key with this context. */
    virtual void viewKeyDown(const QString &context, const QString &key)
    {
        Q_UNUSED(context)
        Q_UNUSED(key)
    }
    /** The user wants to go back. Returns whether there is still something to show. */
    virtual bool viewBack(const QString &context)
    {
        Q_UNUSED(context)
        return false;
    }
    virtual void viewClosed(const QString &context)
    {
        Q_UNUSED(context)
    }

Q_SIGNALS:
    /** Opens a view in place of the page, or changes what is on it. The key that leads back is
     *  not among @p keys. If this is refused, viewClosed() follows. */
    void viewRequested(const QString &context, const QList<ViewKey> &keys);
    // A state of -1 means every state. An empty title or image restores the default.
    void titleRequested(const QString &context, const QString &title, int state);
    void imageRequested(const QString &context, const QString &image, int state);
    void stateRequested(const QString &context, int state);
    void settingsRequested(const QString &context, const QJsonObject &settings);
    void resourcesRequested(const QString &context, const QJsonObject &resources);
    /** Changes parts of the strip above a dial, by their name in the layout. */
    void stripRequested(const QString &context, const QJsonObject &values);
    void stripLayoutRequested(const QString &context, const QString &layout);
    /** What a dial does now, as in ActionDefinition::dialHints. */
    void dialHintsRequested(const QString &context, const QStringList &hints);
    void feedbackRequested(const QString &context, bool ok);
    void actionsChanged();
};
