// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"

#include <QImage>
#include <QPointer>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <functional>

class ActionRegistry;
class DeckController;
class ProfileStore;

/** The selected key as the editor sees it. */
class KeyEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by App")
    Q_PROPERTY(int key READ key WRITE setKey NOTIFY keyChanged)
    /** Whether this is a dial and not a key. */
    Q_PROPERTY(bool isDial READ isDial NOTIFY keyChanged)
    /** What turning, pressing, touching and holding the dial does. May be shorter. */
    Q_PROPERTY(QStringList dialHints READ dialHints NOTIFY changed)
    Q_PROPERTY(bool occupied READ occupied NOTIFY changed)
    Q_PROPERTY(QString context READ context NOTIFY changed)
    Q_PROPERTY(QString actionName READ actionName NOTIFY changed)
    Q_PROPERTY(QString category READ category NOTIFY changed)
    Q_PROPERTY(bool missing READ missing NOTIFY changed)
    /** Whether pressing the key opens an app on the deck itself. */
    Q_PROPERTY(bool isDeckApp READ isDeckApp NOTIFY changed)
    Q_PROPERTY(QStringList stateNames READ stateNames NOTIFY changed)
    Q_PROPERTY(int stateIndex READ stateIndex WRITE setStateIndex NOTIFY changed)
    Q_PROPERTY(bool titleEditable READ titleEditable NOTIFY changed)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY changed)
    Q_PROPERTY(bool titleVisible READ titleVisible WRITE setTitleVisible NOTIFY changed)
    Q_PROPERTY(int titleAlignment READ titleAlignment WRITE setTitleAlignment NOTIFY changed)
    Q_PROPERTY(QColor titleColor READ titleColor WRITE setTitleColor NOTIFY changed)
    Q_PROPERTY(int titleSize READ titleSize WRITE setTitleSize NOTIFY changed)
    Q_PROPERTY(bool titleBold READ titleBold WRITE setTitleBold NOTIFY changed)
    Q_PROPERTY(bool titleItalic READ titleItalic WRITE setTitleItalic NOTIFY changed)
    Q_PROPERTY(bool titleUnderline READ titleUnderline WRITE setTitleUnderline NOTIFY changed)
    /** The key as it looks on the deck. */
    Q_PROPERTY(QImage image READ image NOTIFY imageChanged)
    Q_PROPERTY(bool hasOwnImage READ hasOwnImage NOTIFY changed)
    Q_PROPERTY(QVariantMap settings READ settings WRITE setSettings NOTIFY changed)
    Q_PROPERTY(QUrl settingsComponent READ settingsComponent NOTIFY changed)
    /** The context of the key if its settings are edited on a web page, otherwise empty. */
    Q_PROPERTY(QString settingsPage READ settingsPage NOTIFY settingsPageChanged)
    /** Whether the key is made of other actions. */
    Q_PROPERTY(bool hasSteps READ hasSteps NOTIFY changed)
    /** Whether these are shown instead of the deck. */
    Q_PROPERTY(bool stepsOpen READ stepsOpen WRITE setStepsOpen NOTIFY stepsOpenChanged)
    /** The context of the selected step, or empty for the key itself. The rest is about that then. */
    Q_PROPERTY(QString step READ step WRITE setStep NOTIFY changed)
    /** The lists of steps: objects with name, hint and steps, which have context, name, image and missing. */
    Q_PROPERTY(QVariantList lanes READ lanes NOTIFY lanesChanged)
public:
    KeyEditor(ActionRegistry *registry, ProfileStore *store, QObject *parent = nullptr);

    void setDeck(DeckController *deck);

    int key() const;
    void setKey(int key);
    bool isDial() const;
    QStringList dialHints() const;
    bool occupied() const;
    QString context() const;
    QString actionName() const;
    QString category() const;
    bool missing() const;
    bool isDeckApp() const;
    QStringList stateNames() const;
    int stateIndex() const;
    void setStateIndex(int index);
    bool titleEditable() const;
    QString title() const;
    void setTitle(const QString &title);
    bool titleVisible() const;
    void setTitleVisible(bool visible);
    int titleAlignment() const;
    void setTitleAlignment(int alignment);
    QColor titleColor() const;
    void setTitleColor(const QColor &color);
    int titleSize() const;
    void setTitleSize(int size);
    bool titleBold() const;
    void setTitleBold(bool bold);
    bool titleItalic() const;
    void setTitleItalic(bool italic);
    bool titleUnderline() const;
    void setTitleUnderline(bool underline);
    QImage image() const;
    bool hasOwnImage() const;
    QVariantMap settings() const;
    void setSettings(const QVariantMap &settings);
    QUrl settingsComponent() const;
    QString settingsPage() const;
    bool hasSteps() const;
    bool stepsOpen() const;
    void setStepsOpen(bool open);
    QString step() const;
    void setStep(const QString &context);
    QVariantList lanes() const;

    /** Uses a picture file on the key. Returns false if it is not a readable picture. */
    Q_INVOKABLE bool setImageFile(const QUrl &file);
    /** The same with the content of a picture file. */
    bool setImageData(const QByteArray &data);
    Q_INVOKABLE void setImageIcon(const QString &name);
    Q_INVOKABLE void resetImage();

    /** Adds an action to a list, at @p position or at the end, and selects it. */
    Q_INVOKABLE bool addStep(int lane, const QString &action, int position = -1);
    Q_INVOKABLE void moveStep(const QString &context, int lane, int position);
    Q_INVOKABLE void removeStep(const QString &context);

Q_SIGNALS:
    void keyChanged();
    void changed();
    void settingsPageChanged();
    void imageChanged();
    void stepsOpenChanged();
    void lanesChanged();

private:
    /** The key, or its selected step. */
    const ActionInstance *instance() const;
    const ActionInstance *keyInstance() const;
    /** What an action looks like by default. */
    QImage picture(const ActionInstance &instance, int pixels) const;
    QVariantList readLanes() const;
    void closeSteps();
    /** Follows changes of the key by others. */
    void check();
    KeyAppearance appearance() const;
    void modify(const std::function<void(KeyAppearance &)> &change);

    ActionRegistry *const m_registry;
    ProfileStore *const m_store;
    QPointer<DeckController> m_deck;
    int m_key = -1;
    int m_state = 0;
    QString m_settingsPage;
    bool m_stepsOpen = false;
    QString m_step;
    QVariantList m_lanes;
};
