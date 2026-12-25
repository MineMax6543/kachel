// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/app.h"

#include "core/coreactions.h"
#include "core/deckmanager.h"
#include "import/elgatoprofile.h"
#include "kde/autostart.h"
#include "kde/installedapps.h"

#include <KLocalizedString>

#include <QJSEngine>
#include <QLoggingCategory>

#include <algorithm>

using namespace Qt::StringLiterals;

Q_STATIC_LOGGING_CATEGORY(lcImport, "kachel.import", QtInfoMsg)

namespace
{
/** For example “Multi Action (3), Timer”. */
QString countedNames(const QMap<QString, int> &counts)
{
    QStringList names;
    for (auto it = counts.begin(); it != counts.end(); ++it) {
        names.append(it.value() == 1 ? it.key() : i18nc("name of an action and number of keys", "%1 (%2)", it.key(), it.value()));
    }
    return QLocale().createSeparatedList(names);
}
}

App *App::s_instance = nullptr;

App::App(DeckManager *decks, ActionRegistry *registry, ProfileStore *store, PluginHost *plugins, QObject *parent)
    : QObject(parent)
    , m_decks(decks)
    , m_registry(registry)
    , m_store(store)
    , m_keys(registry)
    , m_actions(registry)
    , m_editor(registry, store)
    , m_plugins(plugins)
    , m_options(store)
{
    s_instance = this;
    connect(decks, &DeckManager::problemChanged, this, &App::problemChanged);
    connect(decks, &DeckManager::decksChanged, this, [this] {
        Q_EMIT decksChanged();
        if (!m_deck) {
            select(m_decks->decks().value(0));
        } else {
            Q_EMIT deckChanged(); // its index may differ now
        }
    });
    connect(decks, &DeckManager::decksChanged, this, [this] {
        const auto all = m_decks->decks();
        for (DeckController *deck : all) {
            deck->followApp(m_activeApp);
        }
    });
    connect(decks, &DeckManager::deckRemoved, this, [this](DeckController *deck) {
        if (deck == m_deck) {
            select(nullptr);
        }
    });
    select(decks->decks().value(0));
}

App::~App()
{
    s_instance = nullptr;
}

App *App::create(QQmlEngine *, QJSEngine *)
{
    Q_ASSERT(s_instance);
    QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership);
    return s_instance;
}

void App::select(DeckController *deck)
{
    if (m_deck) {
        m_deck->disconnect(this);
    }
    m_deck = deck;
    if (deck) {
        connect(deck, &DeckController::structureChanged, this, &App::structureChanged);
        connect(deck, &DeckController::pageChanged, this, &App::pageChanged);
        connect(deck, &DeckController::brightnessChanged, this, &App::brightnessChanged);
    }
    m_keys.setDeck(deck);
    m_editor.setDeck(deck);
    m_options.setDeck(deck);
    Q_EMIT deckChanged();
    Q_EMIT structureChanged();
    Q_EMIT pageChanged();
    Q_EMIT brightnessChanged();
}

bool App::hasDeck() const
{
    return m_deck;
}

QStringList App::deckNames() const
{
    QStringList names;
    const auto decks = m_decks->decks();
    for (const DeckController *deck : decks) {
        names.append(deck->device()->name());
    }
    return names;
}

int App::deckIndex() const
{
    return int(m_decks->decks().indexOf(m_deck));
}

void App::setDeckIndex(int index)
{
    if (DeckController *deck = m_decks->decks().value(index); deck && deck != m_deck) {
        select(deck);
    }
}

QString App::problemTitle() const
{
    switch (m_decks->problem()) {
    case DeckManager::Problem::NoAccess:
        return i18n("No permission to use the deck");
    case DeckManager::Problem::InUse:
        return i18n("Another app is using the deck");
    case DeckManager::Problem::Failed:
        return i18n("The deck does not respond");
    case DeckManager::Problem::None:
        break;
    }
    return i18n("No deck connected");
}

QString App::problemText() const
{
    switch (m_decks->problem()) {
    case DeckManager::Problem::NoAccess:
        return i18n("The access rule for the deck is missing or not active yet. After installing Kachel, unplug the deck and plug it in again.");
    case DeckManager::Problem::InUse:
        return i18nc("%1 is the name of a program", "Quit “%1” to use the deck here. It will be picked up automatically.", m_decks->problemDetail());
    case DeckManager::Problem::Failed:
        return i18n("Unplug the deck and plug it in again.");
    case DeckManager::Problem::None:
        break;
    }
    return i18n("Plug in your Stream Deck XL. It will appear here by itself.");
}

QVariantList App::profiles() const
{
    QVariantList list;
    if (m_deck) {
        for (const Profile &profile : m_deck->profiles()) {
            list.append(QVariantMap{{u"id"_s, profile.id}, {u"name"_s, profile.name}});
        }
    }
    return list;
}

QString App::profileId() const
{
    return m_deck ? m_deck->profile().id : QString();
}

QString App::profileName() const
{
    return m_deck ? m_deck->profile().name : QString();
}

bool App::isProfileFile(const QUrl &file)
{
    return file.isLocalFile()
        && (file.path().endsWith(".streamDeckProfile"_L1, Qt::CaseInsensitive) || file.path().endsWith(".streamDeckProfilesBackup"_L1, Qt::CaseInsensitive));
}

QVariantMap App::importReport() const
{
    return m_importReport;
}

void App::report(const QString &title, const QString &text, const QStringList &notes)
{
    m_importReport = {{u"title"_s, title}, {u"text"_s, text}, {u"notes"_s, notes}};
    Q_EMIT importReportChanged();
}

void App::dismissImportReport()
{
    m_importReport.clear();
    Q_EMIT importReportChanged();
}

void App::importProfiles(const QUrl &file)
{
    const QString failed = i18nc("@title:window", "Profile Not Imported");
    if (!m_deck) {
        report(failed, i18n("Connect your deck first. Profiles belong to a deck."));
        return;
    }
    const DeckDevice *device = m_deck->device();
    ElgatoProfile import = ElgatoProfile::read(file.toLocalFile(), QSize(device->columns(), device->rows()), *m_registry, *m_store);
    if (import.error != ElgatoProfile::Error::None) {
        qCWarning(lcImport).noquote() << "Cannot import" << file.toLocalFile() << "-" << import.detail;
        report(failed, i18n("This file is not a Stream Deck profile, or it is damaged."));
        return;
    }

    QStringList names;
    for (Profile &profile : import.profiles) {
        const auto taken = [this](const QString &name) {
            const auto &profiles = m_deck->profiles();
            return std::ranges::find(profiles, name, &Profile::name) != profiles.end();
        };
        const QString name = profile.name.isEmpty() ? i18nc("name of an imported profile without one", "Imported") : profile.name;
        profile.name = name;
        for (int number = 2; taken(profile.name); ++number) {
            profile.name = i18nc("name of a profile and a number to tell it from others", "%1 (%2)", name, number);
        }
        if (!m_deck->addProfile(profile)) {
            profile.id = createId(); // imported before; the user gets a second copy
            m_deck->addProfile(profile);
        }
        names.append(i18nc("name in quotes", "“%1”", profile.name));
    }
    m_deck->switchProfile(import.profiles.first().id);

    QStringList notes;
    if (import.outside > 0) {
        notes << i18np("One key was left out because this deck has fewer keys.", "%1 keys were left out because this deck has fewer keys.", import.outside);
    }
    if (!import.unsupported.isEmpty()) {
        notes << i18n("Kachel does not have these functions yet: %1. Their keys look the same but do nothing.", countedNames(import.unsupported));
    }
    if (!import.plugins.isEmpty()) {
        notes << i18n("Plugins are missing for these keys: %1. They work once you install the plugin.", countedNames(import.plugins));
    }
    if (import.foreignPaths > 0) {
        notes << i18np("One key opens an app or file on Windows or macOS. Choose what it opens on this computer.",
                       "%1 keys open apps or files on Windows or macOS. Choose what they open on this computer.",
                       import.foreignPaths);
    }
    report(i18np("Profile Imported", "%1 Profiles Imported", int(import.profiles.size())),
           i18np("%2 is ready, with one key.", "%2 is ready, with %1 keys.", import.keys, QLocale().createSeparatedList(names)),
           notes);
}

void App::showSettings(const QString &page)
{
    Q_EMIT settingsRequested(page);
}

QVariantList App::profileApps() const
{
    QVariantList list;
    const QStringList apps = m_deck ? m_deck->profile().apps : QStringList();
    for (const QString &id : apps) {
        const InstalledApps::Info app = InstalledApps::find(id);
        list.append(QVariantMap{{u"id"_s, id}, {u"name"_s, app.name}, {u"icon"_s, app.icon}});
    }
    return list;
}

QStringList App::otherApps() const
{
    return m_otherApps;
}

void App::addProfileApp(const QString &app)
{
    if (m_deck) {
        m_deck->addApp(app);
    }
}

void App::removeProfileApp(const QString &app)
{
    if (m_deck) {
        m_deck->removeApp(app);
    }
}

bool App::autostart()
{
    return Autostart::isEnabled();
}

void App::setAutostart(bool enabled)
{
    Autostart::setEnabled(enabled);
    Q_EMIT autostartChanged();
}

void App::setActiveApp(const QString &appId, const QString &windowClass)
{
    m_activeApp = InstalledApps::idsForWindow(appId, windowClass);
    const auto decks = m_decks->decks();
    for (DeckController *deck : decks) {
        deck->followApp(m_activeApp);
    }
    const bool installed = m_activeApp.isEmpty() || std::ranges::any_of(m_activeApp, [](const QString &id) {
        return InstalledApps::find(id).name != id;
    });
    if (!installed && !m_otherApps.contains(m_activeApp.first())) {
        constexpr int Remembered = 10;
        m_otherApps.prepend(m_activeApp.first());
        m_otherApps = m_otherApps.first(std::min<qsizetype>(m_otherApps.size(), Remembered));
        Q_EMIT otherAppsChanged();
    }
}

QStringList App::pages() const
{
    return m_deck ? m_deck->profile().pageOrder() : QStringList();
}

QString App::pageId() const
{
    return m_deck ? m_deck->page().id : QString();
}

bool App::inFolder() const
{
    return m_deck && m_deck->page().isFolder();
}

int App::brightness() const
{
    return m_deck ? m_deck->brightness() : 0;
}

void App::setBrightness(int percent)
{
    if (m_deck) {
        m_deck->setBrightness(percent);
    }
}

bool App::canPaste() const
{
    return m_clipboard.has_value();
}

KeyGridModel *App::keys()
{
    return &m_keys;
}

ActionListModel *App::actions()
{
    return &m_actions;
}

KeyEditor *App::editor()
{
    return &m_editor;
}

DeckOptions *App::options()
{
    return &m_options;
}

PluginPanel *App::plugins()
{
    return &m_plugins;
}

void App::switchProfile(const QString &id)
{
    if (m_deck) {
        m_deck->switchProfile(id);
    }
}

void App::createProfile(const QString &name)
{
    if (m_deck && !name.trimmed().isEmpty()) {
        m_deck->createProfile(name.trimmed());
    }
}

void App::renameProfile(const QString &name)
{
    if (m_deck) {
        m_deck->renameProfile(m_deck->profile().id, name);
    }
}

void App::removeProfile()
{
    if (m_deck) {
        m_deck->removeProfile(m_deck->profile().id);
    }
}

void App::goToPage(const QString &id)
{
    if (m_deck) {
        m_deck->goToPage(id);
    }
}

void App::addPage()
{
    if (m_deck) {
        m_deck->addPage();
    }
}

void App::removePage()
{
    if (m_deck) {
        m_deck->removePage(m_deck->page().id);
    }
}

bool App::pageHasKeys() const
{
    return m_deck && !m_deck->page().keys.isEmpty();
}

void App::leaveFolder()
{
    if (m_deck) {
        m_deck->leaveFolder();
    }
}

void App::openFolder(int key)
{
    const ActionInstance *instance = m_deck ? m_deck->instance(key) : nullptr;
    if (instance && instance->action == CoreActions::Folder) {
        m_deck->openFolder(instance->settings[CoreActions::FolderPage].toString());
    }
}

void App::assign(int key, const QString &action)
{
    if (m_deck) {
        m_deck->assign(key, action);
    }
}

void App::move(int from, int to)
{
    if (m_deck) {
        m_deck->move(from, to);
    }
}

void App::clearKey(int key)
{
    if (m_deck) {
        m_deck->clear(key);
    }
}

int App::folderSize(int key) const
{
    return m_deck ? m_deck->folderSize(key) : 0;
}

void App::copyKey(int key)
{
    const ActionInstance *instance = m_deck ? m_deck->instance(key) : nullptr;
    if (instance && instance->action != CoreActions::Folder) {
        m_clipboard = *instance;
        Q_EMIT canPasteChanged();
    }
}

void App::pasteKey(int key)
{
    if (m_deck && m_clipboard) {
        m_deck->paste(key, *m_clipboard);
    }
}
