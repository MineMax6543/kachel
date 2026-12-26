// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/app.h"

#include "core/coreactions.h"
#include "core/deckmanager.h"
#include "import/elgatoprofile.h"
#include "kde/autostart.h"
#include "kde/installedapps.h"

#include <KLocalizedString>

#include <QFileInfo>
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
        m_deck->setWatched(false);
    }
    m_deck = deck;
    if (deck) {
        connect(deck, &DeckController::structureChanged, this, &App::structureChanged);
        connect(deck, &DeckController::pageChanged, this, &App::pageChanged);
        connect(deck, &DeckController::viewChanged, this, &App::viewChanged);
        connect(deck, &DeckController::brightnessChanged, this, &App::brightnessChanged);
        connect(deck, &DeckController::historyChanged, this, &App::historyChanged);
        deck->setWatched(m_watching);
    }
    m_keys.setDeck(deck);
    m_editor.setDeck(deck);
    m_options.setDeck(deck);
    Q_EMIT deckChanged();
    Q_EMIT structureChanged();
    Q_EMIT pageChanged();
    Q_EMIT viewChanged();
    Q_EMIT brightnessChanged();
    Q_EMIT historyChanged();
}

bool App::canUndo() const
{
    return m_deck && m_deck->canUndo();
}

bool App::canRedo() const
{
    return m_deck && m_deck->canRedo();
}

void App::undo()
{
    if (m_deck) {
        m_deck->undo();
    }
}

void App::redo()
{
    if (m_deck) {
        m_deck->redo();
    }
}

bool App::watching() const
{
    return m_watching;
}

void App::setWatching(bool watching)
{
    if (watching != m_watching) {
        m_watching = watching;
        if (m_deck) {
            m_deck->setWatched(watching);
        }
        Q_EMIT watchingChanged();
    }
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
            QVariantList apps;
            for (const QString &id : profile.apps) {
                const InstalledApps::Info app = InstalledApps::find(id);
                apps.append(QVariantMap{{u"id"_s, id}, {u"name"_s, app.name}, {u"icon"_s, app.icon}});
            }
            list.append(QVariantMap{{u"id"_s, profile.id},
                                    {u"name"_s, profile.name},
                                    {u"pages"_s, profile.pageOrder().size()},
                                    {u"apps"_s, apps},
                                    {u"carousel"_s, profile.options.carousel},
                                    {u"resume"_s, profile.options.resume},
                                    {u"pageKeys"_s, profile.options.pageKeys},
                                    {u"lastPageKey"_s, profile.options.lastPageKey},
                                    {u"isDefault"_s, profile.id == m_deck->defaultProfile()},
                                    {u"brightness"_s, profile.options.brightness}});
        }
    }
    return list;
}

QVariantList App::deletedProfiles() const
{
    QVariantList list;
    const auto deleted = m_deck ? m_deck->deletedProfiles() : QList<DeletedProfile>();
    for (const DeletedProfile &profile : deleted) {
        list.append(QVariantMap{{u"id"_s, profile.id}, {u"name"_s, profile.name}, {u"time"_s, QLocale().toString(profile.time, QLocale::ShortFormat)}});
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
        && (file.path().endsWith(".kachelProfile"_L1, Qt::CaseInsensitive) || file.path().endsWith(".streamDeckProfile"_L1, Qt::CaseInsensitive) || file.path().endsWith(".streamDeckProfilesBackup"_L1, Qt::CaseInsensitive));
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
        report(failed,
               import.error == ElgatoProfile::Error::Newer ? i18n("This file was made by a newer version of Kachel.")
                                                           : i18n("This file does not contain profiles, or it is damaged."));
        return;
    }

    QStringList names;
    QStringList quoted;
    for (Profile &profile : import.profiles) {
        profile.name = freeName(profile.name.isEmpty() ? i18nc("name of an imported profile without one", "Imported") : profile.name, names);
        names.append(profile.name);
        quoted.append(i18nc("name in quotes", "“%1”", profile.name));
    }
    m_deck->switchProfile(m_deck->importProfiles(import.profiles).first());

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
           i18np("%2 is ready, with one key.", "%2 is ready, with %1 keys.", import.keys, QLocale().createSeparatedList(quoted)),
           notes);
}

void App::showSettings(const QString &page)
{
    Q_EMIT settingsRequested(page);
}

QString App::freeName(const QString &name, const QStringList &taken) const
{
    QStringList names = taken;
    for (const Profile &profile : m_deck->profiles()) {
        names.append(profile.name);
    }
    QString free = name;
    for (int number = 2; names.contains(free); ++number) {
        free = i18nc("name of a profile and a number to tell it from others", "%1 (%2)", name, number);
    }
    return free;
}

QStringList App::otherApps() const
{
    return m_otherApps;
}

void App::setProfileOptions(const QString &id, bool carousel, bool resume, bool pageKeys, bool lastPageKey, int brightness)
{
    if (m_deck) {
        m_deck->setProfileOptions(id, {.carousel = carousel, .resume = resume, .pageKeys = pageKeys, .lastPageKey = lastPageKey, .brightness = brightness});
    }
}

void App::setDefaultProfile(const QString &id)
{
    if (m_deck) {
        m_deck->setDefaultProfile(id);
    }
}

void App::addProfileApp(const QString &id, const QString &app)
{
    if (m_deck) {
        m_deck->addApp(id, app);
    }
}

void App::removeProfileApp(const QString &id, const QString &app)
{
    if (m_deck) {
        m_deck->removeApp(id, app);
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

QString App::viewName() const
{
    const auto *entry = m_deck && m_deck->hasView() ? m_registry->find(m_deck->viewAction()) : nullptr;
    return entry ? entry->definition.name : QString();
}

void App::closeView()
{
    if (m_deck) {
        m_deck->closeView();
    }
}

void App::pressKey(int key)
{
    if (m_deck) {
        m_deck->tap(key);
    }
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

void App::renameProfile(const QString &id, const QString &name)
{
    if (m_deck) {
        m_deck->renameProfile(id, name);
    }
}

QString App::duplicateProfile(const QString &id)
{
    if (m_deck) {
        const auto &profiles = m_deck->profiles();
        if (const auto original = std::ranges::find(profiles, id, &Profile::id); original != profiles.end()) {
            return m_deck->duplicateProfile(id, freeName(original->name));
        }
    }
    return {};
}

void App::moveProfile(const QString &id, int offset)
{
    if (m_deck) {
        const auto &profiles = m_deck->profiles();
        const auto position = std::ranges::find(profiles, id, &Profile::id) - profiles.begin();
        m_deck->moveProfile(id, int(position) + offset);
    }
}

bool App::removeProfile(const QString &id)
{
    return m_deck && m_deck->removeProfile(id);
}

QString App::restoreProfile(const QString &id)
{
    return m_deck ? m_deck->restoreProfile(id) : QString();
}

void App::forgetDeletedProfiles()
{
    if (m_deck) {
        m_deck->forgetDeletedProfiles();
    }
}

QString App::exportName(const QString &id) const
{
    QString name = i18nc("name of a file with all profiles, with a date", "Profiles %1", QDate::currentDate().toString(Qt::ISODate));
    if (m_deck && !id.isEmpty()) {
        const auto &profiles = m_deck->profiles();
        const auto profile = std::ranges::find(profiles, id, &Profile::id);
        name = profile == profiles.end() ? QString() : profile->name.trimmed();
        name.replace(u'/', u'-');
        if (name.isEmpty() || name.startsWith(u'.')) {
            name.prepend(i18nc("start of a file name", "Profile"));
        }
    }
    return name + ".kachelProfile"_L1;
}

bool App::exportProfiles(const QString &id, const QUrl &file)
{
    if (!m_deck || !file.isLocalFile()) {
        return false;
    }
    QStringList ids{id};
    if (id.isEmpty()) {
        ids.clear();
        for (const Profile &profile : m_deck->profiles()) {
            ids.append(profile.id);
        }
    }
    QString path = file.toLocalFile();
    if (!path.endsWith(".kachelProfile"_L1, Qt::CaseInsensitive)) {
        path += ".kachelProfile"_L1; // or it could not be opened again
        if (QFileInfo::exists(path)) { // the file dialog asked about another name
            report(i18nc("@title:window", "Profiles Not Exported"), i18n("There is already a file named “%1”.", QFileInfo(path).fileName()));
            return false;
        }
    }
    const QString problem = m_deck->exportProfiles(ids, path);
    if (!problem.isEmpty()) {
        qCWarning(lcImport).noquote() << "Cannot write" << path << "-" << problem;
        report(i18nc("@title:window", "Profiles Not Exported"), i18n("The file could not be written. Check that there is enough space and that you may write to this folder."));
    }
    return problem.isEmpty();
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
    // Those that came with the page do not count.
    return m_deck && std::ranges::any_of(m_deck->page().keys, [](const ActionInstance &key) {
        return key.action != CoreActions::NextPage && key.action != CoreActions::PreviousPage;
    });
}

void App::leaveFolder()
{
    if (m_deck) {
        m_deck->leaveFolder();
    }
}

void App::openKey(int key)
{
    const ActionInstance *instance = m_deck ? m_deck->instance(key) : nullptr;
    if (instance && instance->action == CoreActions::Folder) {
        m_deck->openFolder(instance->settings[CoreActions::FolderPage].toString());
    } else if (const auto *entry = instance ? m_registry->find(instance->action) : nullptr; entry && entry->definition.opensView) {
        m_deck->tap(key);
    } else if (instance) {
        m_editor.setKey(key);
        m_editor.setStepsOpen(true);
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
