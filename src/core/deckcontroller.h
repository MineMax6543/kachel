// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/actionregistry.h"
#include "core/keyrenderer.h"
#include "core/profilestore.h"
#include "device/deckdevice.h"

#include <QHash>
#include <QSet>
#include <QTimer>

#include <memory>
#include <optional>

/**
 * Runs one deck: shows the current page on it, passes key presses to actions, and applies
 * what the editor and the actions change. Changes are saved shortly after they happen.
 */
class DeckController : public QObject, public DeckNavigator
{
    Q_OBJECT
public:
    DeckController(std::unique_ptr<DeckDevice> device, ProfileStore *store, ActionRegistry *registry, QObject *parent = nullptr);
    ~DeckController() override;

    DeckDevice *device() const;

    // Profiles
    const QList<Profile> &profiles() const;
    const Profile &profile() const;
    QString createProfile(const QString &name);
    /** Adds a finished profile without showing it. Does nothing if there is one with its ID. */
    bool addProfile(const Profile &profile);
    void renameProfile(const QString &id, const QString &name);
    /** The last profile cannot be removed. */
    bool removeProfile(const QString &id);
    bool switchProfile(const QString &id) override;
    /** Links an app to the active profile. An app belongs to one profile at most. */
    void addApp(const QString &app);
    void removeApp(const QString &app);
    /**
     * Shows the profile linked to the app in front, known under any of @p ids. For other apps, a
     * linked profile gives way to the last one that is not linked to any app.
     */
    void followApp(const QStringList &ids);

    // Pages
    const Page &page() const;
    void goToPage(const QString &id);
    void addPage();
    /** The last normal page is emptied instead of removed. */
    void removePage(const QString &id);
    void openFolder(const QString &page) override;
    void leaveFolder() override;
    void turnPage(int offset) override;

    // Keys of the current page
    const ActionInstance *instance(int key) const;
    bool assign(int key, const QString &action);
    /** Places a copy with a new identity. Folders cannot be copied. */
    bool paste(int key, const ActionInstance &source);
    /** Swaps the two keys. */
    void move(int from, int to);
    void clear(int key);
    /** Number of keys in use below the folder on @p key; 0 if it is no folder. */
    int folderSize(int key) const;
    void setAppearance(int key, int state, const KeyAppearance &appearance);
    void setSettings(int key, const QJsonObject &settings);

    /** Describes the key with this context, on whatever page or profile it is. */
    std::optional<ActionEvent> find(const QString &context);
    /** Describes the keys whose actions were told that they are visible. */
    QList<ActionEvent> visible();

    /** The key as the deck shows it. */
    QImage render(int key, int pixels) const;

    int brightness() const override;
    void setBrightness(int percent) override;
    /** Sends everything again, for example after the computer slept. */
    void refresh();
    void saveNow();

Q_SIGNALS:
    void keyUpdated(int key);
    void pageChanged();
    /** The list of profiles, the active one, or the list of pages changed. */
    void structureChanged();
    void brightnessChanged();

private:
    struct Dynamic {
        QString title;
        QImage image;
    };
    struct Location {
        Page *page = nullptr;
        int key = -1;
    };

    Profile &current();
    void showProfile(const QString &id);
    /** The profile for apps without one of their own; empty if every profile is linked. */
    QString homeProfile() const;
    Page &currentPage();
    Location locate(const QString &context);
    bool isShown(const Location &location) const;
    ActionEvent event(int key, const ActionInstance &instance);
    void addMissingStates();
    void appear(int key);
    void disappear(int key);
    void showPage(const QString &id);
    void hidePage();
    void handleKey(int key, bool pressed);
    void attach(ActionBackend *backend);
    void update(int key);
    /** The active profile changed. */
    void markDirty();
    /** The profile containing @p page changed. */
    void markDirty(const QString &page);

    const std::unique_ptr<DeckDevice> m_device;
    ProfileStore *const m_store;
    ActionRegistry *const m_registry;
    DeckSettings m_settings;
    QList<Profile> m_profiles;
    QString m_home; ///< the last shown profile that is not linked to an app
    QString m_page;
    QSet<QString> m_appeared; ///< contexts whose backend was told that they are visible
    QHash<int, QString> m_pressed; ///< key to context, as of the moment it went down
    QHash<QString, QHash<int, Dynamic>> m_dynamic; ///< context, then state
    QHash<QString, KeyRenderer::Overlay> m_overlays;
    QTimer m_saveTimer;
    QSet<QString> m_dirtyProfiles;
    bool m_settingsDirty = false;
};
