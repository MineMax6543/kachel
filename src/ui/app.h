// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/profile.h"
#include "ui/actionlistmodel.h"
#include "ui/deckoptions.h"
#include "ui/keyeditor.h"
#include "ui/keygridmodel.h"
#include "ui/pluginpanel.h"

#include <QPointer>
#include <QVariantList>
#include <QtQmlIntegration>

#include <optional>

class ActionRegistry;
class DeckController;
class DeckManager;
class ProfileStore;
class QQmlEngine;
class QJSEngine;

/** What the interface knows about the app: the chosen deck, its profiles, pages and keys. */
class App : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool hasDeck READ hasDeck NOTIFY deckChanged)
    Q_PROPERTY(QStringList deckNames READ deckNames NOTIFY decksChanged)
    Q_PROPERTY(int deckIndex READ deckIndex WRITE setDeckIndex NOTIFY deckChanged)
    Q_PROPERTY(QString problemTitle READ problemTitle NOTIFY problemChanged)
    Q_PROPERTY(QString problemText READ problemText NOTIFY problemChanged)
    /** In the order of the user: objects with id, name, pages (a number), carousel, resume,
     *  pageKeys, lastPageKey, brightness (see setProfileOptions), isDefault and apps, which have id, name and icon. */
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY structureChanged)
    Q_PROPERTY(QString profileId READ profileId NOTIFY structureChanged)
    Q_PROPERTY(QString profileName READ profileName NOTIFY structureChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    /** Whether the window can be seen. Animated keys need more power then. */
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
    /** Those that can be brought back, the latest first: objects with id, name and time. */
    Q_PROPERTY(QVariantList deletedProfiles READ deletedProfiles NOTIFY structureChanged)
    /** Apps seen in front that are not in the start menu. */
    Q_PROPERTY(QStringList otherApps READ otherApps NOTIFY otherAppsChanged)
    Q_PROPERTY(QStringList pages READ pages NOTIFY structureChanged)
    Q_PROPERTY(QString pageId READ pageId NOTIFY pageChanged)
    Q_PROPERTY(bool inFolder READ inFolder NOTIFY pageChanged)
    /** Name of the action that has filled the deck with keys of its own, or empty. */
    Q_PROPERTY(QString viewName READ viewName NOTIFY viewChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY canPasteChanged)
    Q_PROPERTY(KeyGridModel *keys READ keys CONSTANT)
    Q_PROPERTY(ActionListModel *actions READ actions CONSTANT)
    Q_PROPERTY(KeyEditor *editor READ editor CONSTANT)
    Q_PROPERTY(PluginPanel *plugins READ plugins CONSTANT)
    Q_PROPERTY(DeckOptions *options READ options CONSTANT)
    /** How the last import went: title, text and a list of notes. Empty once read. */
    Q_PROPERTY(QVariantMap importReport READ importReport NOTIFY importReportChanged)
public:
    App(DeckManager *decks, ActionRegistry *registry, ProfileStore *store, PluginHost *plugins, QObject *parent = nullptr);
    ~App() override;

    static App *create(QQmlEngine *, QJSEngine *);

    bool hasDeck() const;
    QStringList deckNames() const;
    int deckIndex() const;
    void setDeckIndex(int index);
    QString problemTitle() const;
    QString problemText() const;
    QVariantList profiles() const;
    QString profileId() const;
    QString profileName() const;
    QVariantList deletedProfiles() const;
    QStringList otherApps() const;
    QStringList pages() const;
    QString pageId() const;
    bool inFolder() const;
    QString viewName() const;
    int brightness() const;
    void setBrightness(int percent);
    bool canPaste() const;
    KeyGridModel *keys();
    ActionListModel *actions();
    KeyEditor *editor();
    PluginPanel *plugins();
    DeckOptions *options();
    QVariantMap importReport() const;
    bool canUndo() const;
    bool canRedo() const;
    bool watching() const;
    void setWatching(bool watching);

    static bool isProfileFile(const QUrl &file);

    /** Tells all decks which app is in front. */
    void setActiveApp(const QString &appId, const QString &windowClass);

    /** Opens the settings window at @p page, such as "plugins", or at the first page. */
    Q_INVOKABLE void showSettings(const QString &page = {});
    Q_INVOKABLE void switchProfile(const QString &id);
    Q_INVOKABLE void createProfile(const QString &name);
    Q_INVOKABLE void renameProfile(const QString &id, const QString &name);
    /** Puts a copy below the original. Returns its ID. */
    Q_INVOKABLE QString duplicateProfile(const QString &id);
    /** Moves a profile up or down in the list. */
    Q_INVOKABLE void moveProfile(const QString &id, int offset);
    /** Deletes a profile so that it can be restored. */
    Q_INVOKABLE bool removeProfile(const QString &id);
    /** The page keys go round, it comes back with its last page, new pages get page keys, and its
     *  brightness in percent or -1. */
    Q_INVOKABLE void setProfileOptions(const QString &id, bool carousel, bool resume, bool pageKeys, bool lastPageKey, int brightness);
    /** The deck starts with this profile. Empty for the one used last. */
    Q_INVOKABLE void setDefaultProfile(const QString &id);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    /** Returns the ID that the profile has now. */
    Q_INVOKABLE QString restoreProfile(const QString &id);
    Q_INVOKABLE void forgetDeletedProfiles();
    /** Writes one profile to a file, or all of them for an empty ID. Reports problems. */
    Q_INVOKABLE bool exportProfiles(const QString &id, const QUrl &file);
    /** A name for that file, without its folder. */
    Q_INVOKABLE QString exportName(const QString &id) const;
    /** Adds the profiles in a file and shows the first one. */
    Q_INVOKABLE void importProfiles(const QUrl &file);
    /** Whether the app starts at login. */
    static bool autostart();
    void setAutostart(bool enabled);
    Q_INVOKABLE void dismissImportReport();
    Q_INVOKABLE void addProfileApp(const QString &id, const QString &app);
    Q_INVOKABLE void removeProfileApp(const QString &id, const QString &app);

    Q_INVOKABLE void goToPage(const QString &id);
    Q_INVOKABLE void addPage();
    Q_INVOKABLE void removePage();
    /** Whether removing the current page would lose keys. */
    Q_INVOKABLE bool pageHasKeys() const;
    Q_INVOKABLE void leaveFolder();
    Q_INVOKABLE void closeView();
    /** Does what pressing the key on the deck does. */
    Q_INVOKABLE void pressKey(int key);
    /** Opens the folder, the view or the steps on a key. */
    Q_INVOKABLE void openKey(int key);

    Q_INVOKABLE void assign(int key, const QString &action);
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void clearKey(int key);
    Q_INVOKABLE int folderSize(int key) const;
    Q_INVOKABLE void copyKey(int key);
    Q_INVOKABLE void pasteKey(int key);

Q_SIGNALS:
    void settingsRequested(const QString &page);
    void decksChanged();
    void deckChanged();
    void problemChanged();
    void structureChanged();
    void pageChanged();
    void viewChanged();
    void brightnessChanged();
    void canPasteChanged();
    void otherAppsChanged();
    void importReportChanged();
    void autostartChanged();
    void historyChanged();
    void watchingChanged();

private:
    void select(DeckController *deck);
    /** The name itself, or with a number if there is such a profile already. */
    QString freeName(const QString &name, const QStringList &taken = {}) const;

    static App *s_instance;
    void report(const QString &title, const QString &text, const QStringList &notes = {});

    DeckManager *const m_decks;
    ActionRegistry *const m_registry;
    ProfileStore *const m_store;
    QPointer<DeckController> m_deck;
    KeyGridModel m_keys;
    ActionListModel m_actions;
    KeyEditor m_editor;
    PluginPanel m_plugins;
    DeckOptions m_options;
    std::optional<ActionInstance> m_clipboard;
    QStringList m_activeApp;
    QStringList m_otherApps;
    QVariantMap m_importReport;
    bool m_watching = false;
};
