// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bridge/bridge.h"
#include "core/actionregistry.h"
#include "core/imageloader.h"
#include "core/profilestore.h"
#include "device/deckdevice.h"

#include <QCache>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

/** What a deck shows while nobody uses it. */
struct Screensaver {
    /** How long nobody has to use the deck and the computer. 0 turns this off. */
    int minutes = 0;
    /** Also ignores the keys while the screen of the computer is locked. */
    bool whenLocked = false;
    /** File with a picture. The deck goes dark without one. */
    QString picture;
};

/** A profile that can be brought back. */
struct DeletedProfile {
    QString id;
    QString name;
    QDateTime time;
};

/**
 * Runs one deck: shows the current page on it, passes key presses to actions, and applies
 * what the editor and the actions change. Changes are saved shortly after they happen.
 *
 * The core keeps the profiles and decides what happens. This class draws the keys and connects
 * it to the device and the actions. References to profiles, pages and keys are valid until the
 * next change.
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
    /**
     * Adds finished profiles without showing them. Those that are here already come in as copies.
     * Returns the IDs that they have now.
     */
    QStringList importProfiles(const QList<Profile> &profiles);
    /** Writes profiles and their pictures to a file. Returns a technical message if that fails. */
    QString exportProfiles(const QStringList &ids, const QString &file) const;
    /** Writes a *.streamDeckProfile file. @p lost gets the actions that do not exist in Elgato's app. */
    QString exportForElgato(const QString &id, const QString &file, const rust::Vec<core::PluginInfo> &plugins, QMap<QString, int> *lost) const;
    /** Returns the ID of the copy. */
    QString duplicateProfile(const QString &id, const QString &name);
    void moveProfile(const QString &id, int position);
    void renameProfile(const QString &id, const QString &name);
    void setProfileOptions(const QString &id, const ProfileOptions &options);
    /** Shows a file with a picture behind all keys of the profile, or nothing for an empty path. */
    void setBackground(const QString &id, const QString &picture);
    /** The profile can be restored. The last one cannot be removed. */
    bool removeProfile(const QString &id);
    bool switchProfile(const QString &id) override;
    /** The one to start with, and for apps without one of their own. May be empty. */
    QString defaultProfile() const;
    void setDefaultProfile(const QString &id);
    /** The latest first. */
    QList<DeletedProfile> deletedProfiles() const;
    /** Returns the ID of the profile, or nothing if it is gone. */
    QString restoreProfile(const QString &id);
    /** Removes all deleted profiles for good. */
    void forgetDeletedProfiles();
    /** Links an app to a profile. An app belongs to one profile at most. */
    void addApp(const QString &profile, const QString &app);
    void removeApp(const QString &profile, const QString &app);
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
    bool showPage(int number) override;
    void sleep() override;

    // Keys and dials of the current page, see DeckSlot
    /** Whether the action is made for keys or dials, whichever this is. */
    bool canAssign(int key, const QString &action) const;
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
    /** The same for a key or step of the current page, by its context. */
    void setSettings(const QString &context, const QJsonObject &settings);

    // Steps of keys on the current page
    /** Adds an action to the end of a list. Returns its context, or nothing if it does not fit. */
    QString addStep(const QString &parent, int lane, const QString &action);
    void moveStep(const QString &context, int lane, int position);
    void removeStep(const QString &context);
    /** Chooses the state that a step brings about. */
    void setStepState(const QString &context, int state);

    // Changes by the user, except for those on the web pages of plugins
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();

    /** Describes the key with this context, on whatever page or profile it is. */
    std::optional<ActionEvent> find(const QString &context);
    /** Describes the keys whose actions were told that they are visible. */
    QList<ActionEvent> visible();

    /** Whether an action has replaced the page with keys of its own, which cannot be edited. */
    bool hasView() const;
    /** What is on a key of the view; empty if nothing is. */
    QString viewKeyName(int key) const;
    /** The action that the view belongs to. */
    QString viewAction() const;
    void closeView();
    /** Does what pressing the key on the deck does. */
    void tap(int key);
    /** The same as pressing or releasing a key or dial by hand. */
    void hold(int slot, bool down);
    void turn(int slot, int ticks);

    /** The key as the deck shows it, with the present picture of an animation. */
    QImage render(int key, int pixels) const;
    /** The strip above a dial; @p scale is 1 for the size on the deck. */
    QImage renderDial(int slot, double scale) const;
    /** What turning, pressing, touching and holding the dial does. May be shorter. */
    QStringList dialHints(int slot) const;
    /** The key of the page, even if a view covers it. */
    QImage renderPage(int key, int pixels) const;

    int viewColumns() const override;
    int viewRows() const override;
    /** Whether the keys to go back and to scroll are at the right edge. */
    bool navigationRight() const override;
    void setNavigationRight(bool right);
    bool fitsDeckApps() const override;
    int brightness() const override;
    void setBrightness(int percent) override;
    Screensaver screensaver() const;
    void setScreensaver(const Screensaver &screensaver);
    /** File with the picture that the deck shows while the app is not running, or empty for its logo. */
    QString exitPicture() const;
    void setExitPicture(const QString &path);
    /** Whether the screensaver covers the keys. The next key press only ends it. */
    bool isAsleep() const;
    /** Shows the screensaver for a moment. */
    void previewScreensaver();
    /** Whether nobody uses the computer. The time until the screensaver starts then. */
    void setAway(bool away);
    /** How long a minute of the screensaver is, for tests. */
    void setIdleMinute(std::chrono::milliseconds length);
    /** Whether the screen of the computer is locked. */
    void setLocked(bool locked);

    /** Whether someone looks at the keys in the editor. */
    void setWatched(bool watched);
    /** Sends everything again, for example after the computer slept. */
    void refresh();
    void saveNow();

Q_SIGNALS:
    void keyUpdated(int key);
    void pageChanged();
    /** The list of profiles, the active one, or the list of pages changed. */
    void structureChanged();
    void brightnessChanged();
    /** The screensaver or the exit picture was set up differently. */
    void optionsChanged();
    void sleepChanged();
    void viewChanged();
    /** There is something else to undo or redo. */
    void historyChanged();
    /** An animated key shows its next picture. Only while someone watches. */
    void frameShown(int key);

private:
    void attach(ActionBackend *backend);
    /** Carries out what the core asks for after a call to it. */
    void run();
    void carryOut(const core::Effect &effect);
    void draw(int key);
    void showView(ActionBackend *backend, const QString &context, const QList<ViewKey> &keys, const QString &page, bool returns, const ViewPopout &popout);
    void closePopout();
    /** The options of the popout and the keys of the view by their number in the core. */
    std::pair<ViewKey, QImage> viewKey(int number) const;
    /** What is on every key of the deck, and whether it is dark. */
    QList<std::pair<int, bool>> viewPlaces() const;
    void drawViewChanges(const QList<std::pair<int, bool>> &before, const QSet<int> &changed = {});
    /** Starts, goes on with, or ends the animation of a key, depending on what it shows. */
    void animate(int key);
    void showNextFrames();
    /** Null for icons and without a choice. Valid until the next call. */
    const Animation *chosenPicture(const QString &reference) const;
    void waitForFrame();
    void handleKey(int key, bool pressed);
    /** Someone uses the deck, so the screensaver has to wait. */
    void noticeUse();
    /** The small screen of the Neo, which shows the page and the time. */
    void drawInfoBar();
    /** The part of the profile's picture that is behind this key, or a null image. */
    QImage background(int key) const;
    /** Pixels to draw keys with, also if the deck itself cannot show them. */
    int keyPixels() const;
    void setIdle(bool idle);
    /** Starts to wait for the screensaver from the beginning, if there is reason to. */
    void waitForIdle();
    /** Fetches the profiles again if they have changed. */
    void sync() const;

    const std::unique_ptr<DeckDevice> m_device;
    ActionRegistry *const m_registry;
    rust::Box<core::Controller> m_core;
    QList<std::pair<ViewKey, QImage>> m_view; ///< what the action filled the view with, also what is not shown
    QList<std::pair<ViewKey, QImage>> m_popout; ///< the options beside one of these keys
    QTimer m_longPressTimer;
    std::function<void()> m_viewLongPress; ///< what it does if it is held until then
    std::function<void()> m_viewPress; ///< what the pressed key of the view does once it is released
    bool m_viewHolds = false; ///< the action waits for viewKeyUp()
    QString m_viewPage; ///< its name, or the ID of its first key
    QHash<QString, int> m_viewStarts; ///< how far others were scrolled, by their m_viewPage
    bool m_viewReturns = false; ///< the view goes back to what it showed before
    QHash<QString, QHash<int, Animation>> m_images; ///< sent by actions; context, then state

    /** The strip above a dial. */
    struct Strip {
        QJsonObject layout; ///< empty until the action asks for another one
        QJsonObject values;
        std::optional<QStringList> hints;
    };
    QHash<QString, Strip> m_strips; ///< by context

    struct Playback {
        Animation animation;
        qsizetype frame = 0;
        qint64 next = 0; ///< when to show the next one, on m_clock
    };
    QHash<int, Playback> m_playing; ///< by key
    mutable QCache<QString, Animation> m_animations; ///< pictures chosen by the user
    mutable std::pair<QString, QImage> m_background; ///< the picture behind all keys by its path
    QElapsedTimer m_clock;
    QTimer m_frameTimer;
    bool m_watched = false;
    QTimer m_saveTimer;
    QTimer m_idleTimer;
    QTimer m_previewTimer;
    QTimer m_minuteTimer; ///< for the clock on the info bar
    std::chrono::milliseconds m_minute = std::chrono::minutes(1);
    bool m_away = false;

    // A copy of what the core has
    mutable QList<Profile> m_profiles;
    mutable qsizetype m_profile = 0;
    mutable qsizetype m_page = 0;
    mutable std::optional<quint64> m_revision;
};
