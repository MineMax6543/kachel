// SPDX-License-Identifier: GPL-3.0-or-later
// Drives the real window with simulated input. Set KACHEL_SHOTS to a folder to get screenshots.
#include "actions/deckactions.h"
#include "actions/multiactions.h"
#include "core/coreactions.h"
#include "core/deckmanager.h"
#include "device/fakedevice.h"
#include "fakemixer.h"
#include "kde/desktopactions.h"
#include "kde/mediaactions.h"
#include "kde/soundactions.h"
#include "kde/systemactions.h"
#include "kde/timeractions.h"
#include "statistics.h"
#include "pluginhost/pluginhost.h"
#include "ui/app.h"
#include "ui/desktop.h"

#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include <QApplication>
#include <QJsonDocument>
#include <QPainter>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqmlextensionplugin.h>
#include <QtWebEngineQuick>

Q_IMPORT_QML_PLUGIN(org_kachel_uiPlugin)

using namespace Qt::StringLiterals;

/** Lets JavaScript hand a value to a C++ function. */
class Receiver : public QObject
{
    Q_OBJECT
public:
    explicit Receiver(std::function<void(const QVariant &)> function)
        : m_function(std::move(function))
    {
    }
    Q_INVOKABLE void take(const QVariant &value)
    {
        m_function(value);
    }

private:
    std::function<void(const QVariant &)> m_function;
};

class TestUi : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<ProfileStore> store;
    FakeMixer mixer;
    std::unique_ptr<ActionRegistry> registry;
    std::unique_ptr<PluginHost> plugins;
    std::unique_ptr<DeckManager> decks;
    std::unique_ptr<App> controller;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QStringList warnings;
    QQuickWindow *window = nullptr;

    DeckController *deck() const
    {
        return decks->decks().value(0);
    }

    static QQuickItem *findItem(QQuickItem *parent, const QString &name)
    {
        if (parent->objectName() == name) {
            return parent;
        }
        const auto children = parent->childItems();
        for (QQuickItem *child : children) {
            if (QQuickItem *found = findItem(child, name)) {
                return found;
            }
        }
        return nullptr;
    }

    QQuickItem *item(const QString &name) const
    {
        QQuickItem *found = nullptr;
        (void)QTest::qWaitFor([&] {
            // The settings have a window of their own.
            const auto windows = QGuiApplication::topLevelWindows();
            for (QWindow *candidate : windows) {
                if (auto *quick = qobject_cast<QQuickWindow *>(candidate); quick && !found && quick->isVisible()) {
                    found = findItem(quick->contentItem(), name);
                }
            }
            return found != nullptr;
        }, 3000);
        if (!found) {
            qWarning() << "No item" << name;
        }
        return found;
    }

    QPoint center(const QString &name) const
    {
        const QQuickItem *target = item(name);
        return target ? target->mapToScene(QPointF(target->width() / 2, target->height() / 2)).toPoint() : QPoint();
    }

    /** Scrolls the list to an action, which does not exist as an item before. */
    void reveal(const QString &name)
    {
        const ActionListModel *actions = controller->actions();
        for (int row = 0; row < actions->rowCount(); ++row) {
            if (name == "action:"_L1 + actions->index(row).data(ActionListModel::UuidRole).toString()) {
                constexpr int Contain = 4;
                QMetaObject::invokeMethod(item(u"actionList"_s), "positionViewAtIndex", Q_ARG(int, row), Q_ARG(int, Contain));
            }
        }
    }

    void drag(const QString &from, const QString &to)
    {
        reveal(from);
        QTest::qWait(50); // until nothing moves any more
        const QPoint start = center(from);
        const QPoint end = center(to);
        QTest::mousePress(window, Qt::LeftButton, {}, start);
        for (int i = 1; i <= 10; ++i) {
            QTest::mouseMove(window, start + (end - start) * i / 10, 10);
        }
        QTest::mouseRelease(window, Qt::LeftButton, {}, end, 10);
        QTest::qWait(30);
    }

    void click(const QString &name)
    {
        // Keeps separate clicks from being taken for a double click.
        QTest::qWait(QApplication::doubleClickInterval() + 20);
        if (const QQuickItem *target = item(name)) {
            QTest::mouseClick(target->window(), Qt::LeftButton, {}, center(name));
        }
        QTest::qWait(30);
    }

    /** The payloads that the settings pages of the scripted plugin sent to it. */
    QList<QJsonObject> fromPages(const QString &context = {}) const
    {
        QList<QJsonObject> payloads;
        QFile file(dir->filePath(u"plugins/dev.kachel.scripted.sdPlugin/received.jsonl"_s));
        if (file.open(QIODevice::ReadOnly)) {
            const auto lines = file.readAll().split('\n');
            for (const QByteArray &line : lines) {
                const QJsonObject message = QJsonDocument::fromJson(line).object();
                if (message["event"_L1] == "sendToPlugin"_L1 && (context.isEmpty() || message["context"_L1] == context)) {
                    payloads.append(message["payload"_L1].toObject());
                }
            }
        }
        return payloads;
    }

    static QString scriptedPlugin()
    {
        return QStringLiteral(TEST_PLUGINS "/streamed.streamDeckPlugin");
    }

    void installScriptedPlugin()
    {
        QVERIFY(plugins->install(PluginInstaller::inspect(scriptedPlugin())));
        QTRY_COMPARE(plugins->plugins().first()->status(), PluginBackend::Status::Running);
    }

    QVariant runInPage(const QString &script)
    {
        QVariant result;
        bool done = false;
        const QJSValue callback = engine->newQObject(new Receiver([&](const QVariant &value) {
            result = value;
            done = true;
        })).property(u"take"_s);
        QMetaObject::invokeMethod(item(u"pluginPage"_s), "runJavaScript", Q_ARG(QString, script), Q_ARG(QJSValue, callback));
        (void)QTest::qWaitFor([&] {
            return done;
        });
        return result;
    }

    void type(const QString &text)
    {
        for (const QChar letter : text) {
            QTest::keyClick(window, letter.toLatin1());
        }
    }

    QQuickWindow *settingsWindow() const
    {
        const auto windows = QGuiApplication::topLevelWindows();
        for (QWindow *candidate : windows) {
            if (candidate->objectName() == "settingsWindow"_L1) {
                return qobject_cast<QQuickWindow *>(candidate);
            }
        }
        return nullptr;
    }

    void shot(const QString &name, QQuickWindow *of = nullptr)
    {
        const QString folder = qEnvironmentVariable("KACHEL_SHOTS");
        if (!folder.isEmpty()) {
            QTest::qWait(400);
            (of ? of : window)->grabWindow().save(folder + u'/' + name + u".png"_s);
        }
    }

private Q_SLOTS:
    void init()
    {
        dir = std::make_unique<QTemporaryDir>();
        store = std::make_unique<ProfileStore>(dir->path());
        registry = std::make_unique<ActionRegistry>();
        registry->add(std::make_unique<DeckActions>());
        registry->add(std::make_unique<MultiActions>());
        registry->add(std::make_unique<DesktopActions>(dir->filePath(u"token"_s)));
        registry->add(std::make_unique<MediaActions>(&mixer));
        registry->add(std::make_unique<SoundActions>());
        registry->add(std::make_unique<SystemActions>());
        registry->add(std::make_unique<TimerActions>());
        Desktop::setMixer(&mixer);
        plugins = std::make_unique<PluginHost>(registry.get(), PluginHost::Paths{dir->filePath(u"plugins"_s), dir->filePath(u"settings"_s), dir->filePath(u"logs"_s), QString()});
        decks = std::make_unique<DeckManager>(store.get(), registry.get());
        plugins->setDecks(decks.get());
        plugins->start();
        controller = std::make_unique<App>(decks.get(), registry.get(), store.get(), plugins.get());
        const auto backends = registry->backends();
        for (const ActionBackend *backend : backends) {
            controller->actions()->setExpanded(backend->id(), true);
        }
        engine = std::make_unique<QQmlApplicationEngine>();
        warnings.clear();
        connect(engine.get(), &QQmlEngine::warnings, this, [this](const QList<QQmlError> &errors) {
            for (const QQmlError &error : errors) {
                if (!error.toString().contains("/org/kde/kirigami/dialogs/"_L1)) { // a mistake of Kirigami 6.24
                    warnings.append(error.toString());
                }
            }
        });
        KLocalization::setupLocalizedContext(engine.get());
        engine->loadFromModule("org.kachel.ui", "Main");
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().value(0));
        QVERIFY(window);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
    }

    void cleanup()
    {
        engine.reset();
        controller.reset();
        decks.reset();
        plugins.reset();
        registry.reset();
        QCOMPARE(warnings, QStringList());
    }

    void deckAppearsAndGoes()
    {
        QVERIFY(!controller->hasDeck());
        shot(u"no-deck"_s);
        decks->addVirtualDeck();
        QVERIFY(controller->hasDeck());
        QVERIFY(item(u"key31"_s));
    }

    void unplugWhileEditing()
    {
        decks->addVirtualDeck();
        drag(u"action:kachel.website"_s, u"key6"_s);
        QCOMPARE(controller->editor()->key(), 6);
        Q_EMIT deck()->device()->disconnected();
        QTRY_VERIFY(!controller->hasDeck());
        QTest::qWait(50);
        decks->addVirtualDeck();
        QVERIFY(controller->hasDeck());
        QVERIFY(deck()->instance(6));
        click(u"key6"_s);
        QCOMPARE(controller->editor()->key(), 6);
        QVERIFY(item(u"urlField"_s));
    }

    void buildAPage()
    {
        decks->addVirtualDeck();
        drag(u"action:kachel.website"_s, u"key10"_s);
        QVERIFY(deck()->instance(10));
        QCOMPARE(deck()->instance(10)->action, u"kachel.website"_s);
        QCOMPARE(controller->editor()->key(), 10);

        click(u"titleField"_s);
        for (const char c : {'K', 'D', 'E'}) {
            QTest::keyClick(window, c);
        }
        QCOMPARE(deck()->instance(10)->appearance.first().title.toUpper(), u"KDE"_s);
        click(u"urlField"_s);
        for (const char c : {'k', 'd', 'e', '.', 'o', 'r', 'g'}) {
            QTest::keyClick(window, c);
        }
        QCOMPARE(deck()->instance(10)->settings["url"_L1].toString(), u"kde.org"_s);

        const QString context = deck()->instance(10)->context;
        drag(u"key10"_s, u"key3"_s);
        QVERIFY(!deck()->instance(10));
        QCOMPARE(deck()->instance(3)->context, context);
        QCOMPARE(controller->editor()->key(), 3);

        drag(u"action:kachel.brightness"_s, u"key0"_s);
        drag(u"action:kachel.page.next"_s, u"key31"_s);
        drag(u"action:kachel.profile.switch"_s, u"key8"_s);
        shot(u"editor"_s);

        // Dropping next to the deck changes nothing.
        const auto before = deck()->page().keys.size();
        drag(u"key3"_s, u"titleField"_s);
        QCOMPARE(deck()->page().keys.size(), before);

        click(u"key3"_s);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Right);
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QVERIFY(deck()->instance(4));
        QTest::keyClick(window, Qt::Key_Delete);
        QVERIFY(!deck()->instance(4));
    }

    void dragLeavesNoHighlight()
    {
        decks->addVirtualDeck();
        const QString name = u"action:kachel.website"_s;
        const QPoint start = center(name);
        QTest::mouseMove(window, start);
        const QQuickItem *row = item(name);
        QTRY_VERIFY(row->property("lit").toBool());
        // Lets go above the row itself, so that the pointer never leaves it.
        QTest::mousePress(window, Qt::LeftButton, {}, start);
        for (int i = 1; i <= 40; ++i) {
            QTest::mouseMove(window, start - QPoint(i, 0), 2);
        }
        QVERIFY(row->property("dragged").toBool());
        QTest::mouseRelease(window, Qt::LeftButton, {}, start - QPoint(40, 0), 5);
        QTest::qWait(50);
        QVERIFY(row->property("hovered").toBool());
        QVERIFY(!row->property("lit").toBool());
        // A new visit lights it up as usual.
        QTest::mouseMove(window, center(u"key10"_s));
        QTRY_VERIFY(!row->property("hovered").toBool());
        QTest::mouseMove(window, start);
        QTRY_VERIFY(row->property("lit").toBool());
        drag(name, u"key10"_s);
        QVERIFY(deck()->instance(10));
        QVERIFY(!row->property("lit").toBool());
    }

    void profileOptions()
    {
        decks->addVirtualDeck();
        const QString id = controller->profileId();
        const auto options = [&] {
            return deck()->profile().options;
        };
        click(u"profileBox"_s);
        QTest::qWait(300);
        click(u"profileOptions"_s);
        QTest::qWait(400);
        shot(u"profile-options"_s);
        click(u"lastPageKeySwitch"_s);
        QTRY_VERIFY(options().lastPageKey);
        click(u"carouselSwitch"_s);
        QTRY_VERIFY(!options().carousel);
        QTRY_VERIFY(!item(u"lastPageKeySwitch"_s)->isVisible());
        click(u"resumeSwitch"_s);
        QTRY_VERIFY(options().resume);
        click(u"pageKeysSwitch"_s);
        QTRY_VERIFY(!options().pageKeys);
        click(u"defaultSwitch"_s);
        QTRY_COMPARE(deck()->defaultProfile(), id);
        click(u"ownBrightnessSwitch"_s);
        QTRY_COMPARE(options().brightness, controller->brightness());
        QTest::qWait(300);
        shot(u"profile-options-changed"_s);
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::qWait(300);

        // A picture behind the keys
        QImage wall(1024, 600, QImage::Format_RGB32);
        QPainter painter(&wall);
        QLinearGradient sky(0, 0, 1024, 600);
        sky.setColorAt(0, QColor(20, 40, 120));
        sky.setColorAt(0.6, QColor(200, 80, 120));
        sky.setColorAt(1, QColor(250, 190, 90));
        painter.fillRect(wall.rect(), sky);
        painter.setPen(QPen(Qt::white, 12));
        painter.drawLine(0, 600, 1024, 0);
        painter.end();
        const QString path = dir->filePath(u"wall.png"_s);
        QVERIFY(wall.save(path));
        controller->assign(9, u"kachel.website"_s);
        QVERIFY(!controller->setProfileBackground(id, QUrl::fromLocalFile(dir->path())));
        QVERIFY(controller->setProfileBackground(id, QUrl::fromLocalFile(path)));
        shot(u"background"_s);

        // Opens with what is set, also for another profile.
        controller->createProfile(u"Other"_s);
        click(u"profileBox"_s);
        QTest::qWait(300);
        click(u"profileOptions"_s);
        QTest::qWait(300);
        QVERIFY(item(u"carouselSwitch"_s)->property("checked").toBool());
        QVERIFY(!item(u"ownBrightnessSwitch"_s)->property("checked").toBool());
        QCOMPARE(options(), ProfileOptions());
        QVERIFY(controller->profileId() != id);
    }

    void multiActions()
    {
        decks->addVirtualDeck();
        KeyEditor *editor = controller->editor();
        const auto names = [&](int lane) {
            QStringList names;
            const auto steps = editor->lanes().at(lane).toMap()["steps"_L1].toList();
            for (const QVariant &step : steps) {
                names.append(step.toMap()["name"_L1].toString());
            }
            return names;
        };
        drag(u"action:kachel.keylogic"_s, u"key2"_s);
        QVERIFY(deck()->instance(2));
        click(u"editSteps"_s);
        QVERIFY(editor->stepsOpen());
        QCOMPARE(editor->lanes().size(), 3);
        QVERIFY(!item(u"deckGrid"_s)->isVisible());
        drag(u"action:kachel.website"_s, u"lane0"_s);
        QCOMPARE(names(0), QStringList{u"Open Website"_s});
        QCOMPARE(editor->step(), deck()->instance(2)->steps[0].context);
        click(u"urlField"_s);
        type(u"kde.org"_s);
        QCOMPARE(deck()->instance(2)->steps[0].settings["url"_L1].toString(), u"kde.org"_s);
        QVERIFY(deck()->instance(2)->settings.isEmpty());
        drag(u"action:kachel.command"_s, u"step0:0"_s); // before the other one
        QCOMPARE(names(0), (QStringList{u"Run Command"_s, u"Open Website"_s}));
        drag(u"action:kachel.hotkey.switch"_s, u"lane2"_s);
        QCOMPARE(names(2), QStringList{u"Hotkey Switch"_s});
        QVERIFY(item(u"stateBox"_s)->isVisible());
        drag(u"step0:0"_s, u"lane1"_s);
        QCOMPARE(names(1), QStringList{u"Run Command"_s});
        QCOMPARE(names(0), QStringList{u"Open Website"_s});
        click(u"addDelay0"_s);
        QCOMPARE(names(0).size(), 2);
        QVERIFY(item(u"delayBox"_s));
        shot(u"key-logic"_s);
        drag(u"step0:1"_s, u"step0:0"_s);
        QCOMPARE(names(0).last(), u"Open Website"_s);
        // What does not fit is refused.
        const auto before = deck()->instance(2)->steps.size();
        drag(u"action:kachel.folder"_s, u"lane1"_s);
        QCOMPARE(deck()->instance(2)->steps.size(), before);

        click(u"step0:0"_s);
        QTest::keyClick(window, Qt::Key_Delete);
        QCOMPARE(names(0), QStringList{u"Open Website"_s});
        QCOMPARE(editor->step(), QString());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(names(0).size(), 2);
        click(u"closeSteps"_s);
        QVERIFY(!editor->stepsOpen());
        QVERIFY(item(u"deckGrid"_s)->isVisible());
        QCOMPARE(editor->key(), 2);
        QTest::mouseDClick(window, Qt::LeftButton, {}, center(u"key2"_s));
        QTRY_VERIFY(editor->stepsOpen());
        // Leaves with the page.
        controller->addPage();
        QVERIFY(!editor->stepsOpen());
        QTest::qWait(300); // the picture of the refusal fades
    }

    void undoAndRedo()
    {
        decks->addVirtualDeck();
        QVERIFY(!item(u"undoButton"_s)->isEnabled());
        drag(u"action:kachel.timer"_s, u"key4"_s);
        shot(u"timer"_s);
        click(u"titleField"_s);
        type(u"tea"_s);
        QCOMPARE(deck()->instance(4)->appearance.first().title, u"tea"_s);
        // The text field undoes its own changes first, the rest is up to the deck.
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(deck()->instance(4)->appearance.first().title, QString());
        type(u"milk"_s);
        click(u"key4"_s);
        click(u"undoButton"_s);
        QCOMPARE(deck()->instance(4)->appearance.first().title, QString());
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(!deck()->instance(4));
        QVERIFY(!deck()->canUndo());
        click(u"redoButton"_s);
        QVERIFY(deck()->instance(4));
        QTest::keyClick(window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(deck()->instance(4)->appearance.first().title, u"milk"_s);
    }

    void folders()
    {
        decks->addVirtualDeck();
        drag(u"action:kachel.folder"_s, u"key5"_s);
        QTest::qWait(QApplication::doubleClickInterval() + 20);
        QTest::mouseDClick(window, Qt::LeftButton, {}, center(u"key5"_s));
        QTRY_VERIFY(controller->inFolder());
        drag(u"action:kachel.website"_s, u"key12"_s);
        shot(u"folder"_s);
        auto *device = static_cast<FakeDevice *>(deck()->device());
        device->press(0);
        device->release(0);
        QVERIFY(!controller->inFolder());

        // A folder in use is only deleted after a question.
        click(u"key5"_s);
        QTest::keyClick(window, Qt::Key_Delete);
        QTest::qWait(300);
        QVERIFY(deck()->instance(5));
        shot(u"delete-folder"_s);
    }

    void titlePosition()
    {
        decks->addVirtualDeck();
        drag(u"action:kachel.website"_s, u"key0"_s);
        const auto alignment = [this] {
            return int(deck()->instance(0)->appearance.first().style.alignment);
        };
        const auto shown = [this] {
            QList<bool> checked;
            for (int i = 0; i < 3; ++i) {
                checked << item(u"alignment"_s + QString::number(i))->property("checked").toBool();
            }
            return checked;
        };
        click(u"titleStyle"_s);
        QCOMPARE(shown(), (QList<bool>{false, false, true}));
        shot(u"title-style"_s);
        click(u"alignment0"_s);
        QCOMPARE(alignment(), 0);
        QCOMPARE(shown(), (QList<bool>{true, false, false}));
        click(u"alignment0"_s); // choosing it again must not unselect it
        QCOMPARE(shown(), (QList<bool>{true, false, false}));
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::qWait(300);
        drag(u"action:kachel.website"_s, u"key1"_s); // a new key shows its own values
        click(u"titleStyle"_s);
        QCOMPARE(shown(), (QList<bool>{false, false, true}));
    }

    void linkProfileToApp()
    {
        decks->addVirtualDeck();
        const QString home = controller->profileId();
        controller->createProfile(u"Browser"_s);
        const QString browser = controller->profileId();
        QVERIFY(home != browser);
        auto *dialog = engine->rootObjects().first()->findChild<QObject *>(u"profileAppsDialog"_s);
        QVERIFY(dialog);
        QMetaObject::invokeMethod(dialog, "openFor", Q_ARG(QString, browser));
        QVERIFY(item(u"profileApps"_s));
        controller->addProfileApp(browser, u"org.example.browser"_s);
        QCOMPARE(item(u"profileApps"_s)->property("count").toInt(), 1);
        QTest::qWait(300);
        shot(u"profile-apps"_s);

        controller->setActiveApp(u"org.example.editor"_s, {});
        QCOMPARE(controller->profileId(), home);
        controller->setActiveApp(u"org.example.Browser"_s, u"browser"_s);
        QCOMPARE(controller->profileId(), browser);
        controller->setActiveApp({}, {});
        QCOMPARE(controller->profileId(), home);
        QCOMPARE(controller->otherApps(), (QStringList{u"org.example.Browser"_s, u"org.example.editor"_s}));
    }

    void desktopActions()
    {
        decks->addVirtualDeck();
        const auto settings = [this](int key) {
            return deck()->instance(key)->settings;
        };
        drag(u"action:kachel.app"_s, u"key0"_s);
        click(u"appButton"_s);
        QVERIFY(item(u"appSearch"_s));
        QTest::qWait(300);
        shot(u"choose-app"_s);
        QTest::keyClick(window, Qt::Key_Escape);
        QTest::qWait(300);

        drag(u"action:kachel.command"_s, u"key1"_s);
        click(u"commandField"_s);
        for (const char c : {'l', 's'}) {
            QTest::keyClick(window, c);
        }
        QCOMPARE(settings(1)["command"_L1].toString(), u"ls"_s);

        drag(u"action:kachel.hotkey"_s, u"key2"_s);
        QMetaObject::invokeMethod(item(u"hotkeyRecorder"_s), "startCapturing");
        QTest::qWait(50);
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
        QTRY_COMPARE(settings(2)["keys"_L1].toString(), u"Ctrl+Alt+T"_s);
        shot(u"hotkey"_s);

        drag(u"action:kachel.text"_s, u"key3"_s);
        click(u"textField"_s);
        QTest::keyClick(window, 'x');
        QTest::keyClick(window, Qt::Key_Return);
        QTest::keyClick(window, 'y');
        QCOMPARE(settings(3)["text"_L1].toString(), u"x\ny"_s);
        shot(u"type-text"_s);

        drag(u"action:kachel.open"_s, u"key4"_s);
        click(u"pathField"_s);
        for (const char c : {'~', '/'}) {
            QTest::keyClick(window, c);
        }
        QCOMPARE(settings(4)["path"_L1].toString(), u"~/"_s);

        drag(u"action:kachel.desktop"_s, u"key5"_s);
        item(u"targetBox"_s)->forceActiveFocus(); // the opened list looks different in every version
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_COMPARE(settings(5)["mode"_L1].toString(), u"previous"_s);

        drag(u"action:kachel.shortcut"_s, u"key6"_s);
        QVERIFY(item(u"shortcutGroup"_s));
        drag(u"action:kachel.activity"_s, u"key7"_s);
        QVERIFY(item(u"targetBox"_s));
        shot(u"desktop-actions"_s);
    }

    void mediaActions()
    {
        decks->addVirtualDeck();
        controller->assign(0, u"kachel.media"_s);
        click(u"key0"_s);
        QVERIFY(item(u"mediaCommand"_s));
        controller->assign(1, u"kachel.nowplaying"_s);
        click(u"key1"_s);
        click(u"key2"_s);
        controller->assign(2, u"kachel.volume"_s);
        QTRY_COMPARE(item(u"volumeTarget"_s)->property("count").toInt(), 2);
        QTRY_COMPARE(item(u"volumeTarget"_s)->property("count").toInt(), 3); // the app comes later
        item(u"volumeTarget"_s)->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_COMPARE(deck()->instance(2)->settings["target"_L1].toString(), u"Music"_s);
        mixer.names = {u"Browser"_s, u"Music"_s};
        Q_EMIT mixer.changed();
        QTRY_COMPARE(item(u"volumeTarget"_s)->property("count").toInt(), 4);
        QCOMPARE(item(u"volumeTarget"_s)->property("displayText").toString(), u"Music"_s);
        controller->assign(3, u"kachel.volume"_s);
        click(u"key3"_s);
        item(u"volumeCommand"_s)->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_End);
        QTRY_COMPARE(deck()->instance(3)->settings["command"_L1].toString(), u"mute"_s);
        click(u"key2"_s);
        shot(u"media-actions"_s);
    }

    void systemActions()
    {
        Statistics statistics;
        if (!statistics.start()) {
            QSKIP("ksystemstats is not installed");
        }
        decks->addVirtualDeck();
        for (int key = 0; key < 3; ++key) {
            controller->assign(key, u"kachel.sensor"_s);
        }
        const auto choose = [this](const QString &key, const QString &text, const QString &sensor) {
            click(key);
            click(u"sensorButton"_s);
            QTRY_VERIFY(item(u"sensorSearch"_s)->hasActiveFocus());
            type(text);
            QTest::qWait(300); // a pause in typing chooses nothing
            shot(u"sensor-search"_s);
            QCOMPARE(item(u"sensorSearch"_s)->property("text").toString(), text);
            click("sensor:"_L1 + sensor);
            QTRY_VERIFY(!findItem(window->contentItem(), u"sensorList"_s));
        };
        choose(u"key1"_s, u"memory usage"_s, u"memory/physical/usedPercent"_s);
        QTRY_COMPARE(deck()->instance(1)->settings["sensor"_L1].toString(), u"memory/physical/usedPercent"_s);
        QCOMPARE(deck()->instance(1)->settings["name"_L1].toString(), u"Memory usage"_s);
        choose(u"key2"_s, u"network download"_s, u"network/all/download"_s);
        QTRY_COMPARE(deck()->instance(2)->settings["sensor"_L1].toString(), u"network/all/download"_s);
        click(u"sensorLabel"_s);
        type(u"Net"_s);
        QTRY_COMPARE(deck()->instance(2)->settings["label"_L1].toString(), u"Net"_s);
        QTest::qWait(3500);
        shot(u"system-actions"_s);
        click(u"sensorButton"_s);
        QTRY_VERIFY(item(u"sensorSearch"_s)->hasActiveFocus());
        QTest::qWait(300);
        shot(u"sensor-picker"_s);
    }

    void taskManager()
    {
        Statistics statistics;
        if (!statistics.start()) {
            QSKIP("ksystemstats is not installed");
        }
        decks->addVirtualDeck();
        drag(u"action:kachel.taskmanager"_s, u"key9"_s);
        controller->assign(1, u"kachel.timer"_s);
        const QImage page = deck()->render(1, 96);
        auto *device = static_cast<FakeDevice *>(deck()->device());
        device->press(9);
        device->release(9);
        QVERIFY(deck()->hasView());
        QTest::qWait(3500);
        shot(u"task-manager"_s);
        QVERIFY(deck()->render(1, 96) != page);
        // The window shows the same, where clicks press keys instead of changing them.
        drag(u"action:kachel.sensor"_s, u"key12"_s);
        QVERIFY(!deck()->instance(12));
        const QImage before = controller->editor()->image();
        click(u"key8"_s); // stays free
        QVERIFY(deck()->viewKeyName(8).isEmpty() && deck()->viewKeyName(1).startsWith("CPU "_L1));
        click(u"key9"_s);
        QTest::qWait(300);
        QVERIFY(!deck()->viewKeyName(1).isEmpty() && deck()->viewKeyName(15).isEmpty());
        QCOMPARE(controller->editor()->image(), before);
        shot(u"task-manager-program"_s);
        QCOMPARE(deck()->viewKeyName(2), u"CPU"_s);
        QCOMPARE(deck()->viewKeyName(10), u"Disk"_s); // right below
        QVERIFY(deck()->viewKeyName(17).startsWith("CPU "_L1) && deck()->viewKeyName(23).startsWith("CPU "_L1)); // graphs over whole rows
        QVERIFY(deck()->viewKeyName(25).startsWith("Memory "_L1) && deck()->viewKeyName(31).startsWith("Memory "_L1));
        QVERIFY(deck()->viewKeyName(5).isEmpty() && deck()->viewKeyName(7).isEmpty());
        QVERIFY(QStringList({QString(), u"Quit App"_s}).contains(deck()->viewKeyName(6))); // parts of the system stay
        click(u"key0"_s);
        QVERIFY(deck()->hasView() && !deck()->viewKeyName(15).isEmpty());
        click(u"key0"_s);
        QVERIFY(!deck()->hasView());
        QCOMPARE(device->keyImage(1), deck()->render(1, device->pictureSize(1).width()));
        QCOMPARE(deck()->render(1, 96), page);
        controller->openKey(9);
        QVERIFY(deck()->hasView());
        click(u"closeView"_s);
        QVERIFY(!deck()->hasView());
        controller->openKey(9);
        controller->clearKey(9);
        QVERIFY(!deck()->hasView());
    }

    void taskManagerPages()
    {
        Statistics statistics;
        if (!statistics.start()) {
            QSKIP("ksystemstats is not installed");
        }
        decks->addVirtualDeck();
        controller->assign(9, u"kachel.taskmanager"_s);
        controller->openKey(9);
        QVERIFY(deck()->hasView());
        QTest::qWait(500);
        for (const auto &[key, name] : {std::pair(1, u"cpu"_s), std::pair(3, u"memory"_s), std::pair(4, u"gpu"_s), std::pair(5, u"disk"_s), std::pair(6, u"network"_s)}) {
            const QString first = deck()->viewKeyName(7);
            click(u"key%1"_s.arg(key));
            QTest::qWait(name == "gpu"_L1 ? 6000 : name == "disk"_L1 ? 4000 : 2000);
            shot(u"task-manager-"_s + name);
            if (deck()->viewKeyName(7) != first) { // or there is no graphics card to measure
                click(u"key0"_s);
            }
        }
        QVERIFY(deck()->hasView());
        QCOMPARE(deck()->viewKeyName(7), u"Sorted by CPU"_s);
    }

    void deckApps()
    {
        mixer.levels[u"Browser"_s] = {65, false, u"firefox"_s};
        mixer.levels[u"Call"_s] = {80, true, {}};
        for (const auto &[model, name] : {std::pair(u"xl"_s, u"xl"_s), std::pair(u"mk2"_s, u"mk2"_s), std::pair(u"plus-xl"_s, u"plus-xl"_s)}) {
            decks->addVirtualDeck(model);
            controller->setDeckIndex(int(decks->decks().size()) - 1);
            DeckController *const deck = decks->decks().last();
            controller->assign(4, u"kachel.mixer"_s);
            controller->openKey(4);
            QVERIFY(deck->hasView());
            QTest::qWait(600);
            mixer.names = {u"Browser"_s, u"Call"_s, u"Music"_s};
            Q_EMIT mixer.changed();
            QCOMPARE(deck->viewKeyName(1), u"Speakers 40%"_s);
            shot(u"mixer-"_s + name);
            if (name == "xl"_L1) {
                // The key goes on while it is held.
                auto *device = static_cast<FakeDevice *>(deck->device());
                device->press(17);
                QTest::qWait(900);
                device->release(17);
                const int percent = mixer.levels[AudioMixer::Output].percent;
                QVERIFY(percent <= 30);
                QTest::qWait(300);
                QCOMPARE(mixer.levels[AudioMixer::Output].percent, percent);
                // A click in the window lets go again.
                mixer.levels[AudioMixer::Output].percent = 40;
                click(u"key17"_s);
                QTest::qWait(700);
                QCOMPARE(mixer.levels[AudioMixer::Output].percent, 35);
                mixer.levels[AudioMixer::Output].percent = 40;
            }
            click(u"key0"_s);
            QVERIFY(!deck->hasView());
        }

        controller->setDeckIndex(0);
        const QString home = controller->profileId();
        controller->createProfile(u"Terminal"_s);
        const QString other = controller->profileId();
        controller->switchProfile(home);
        click(u"key6"_s);
        controller->assign(6, u"kachel.windows"_s);
        QVERIFY(controller->editor()->isDeckApp());
        controller->openKey(6);
        QVERIFY(deck()->hasView());
        // What KWin would say.
        for (ActionBackend *backend : registry->backends()) {
            if (auto *actions = qobject_cast<DesktopActions *>(backend)) {
                auto *list = actions->findChild<WindowList *>();
                QVERIFY(list);
                list->report(uR"([{"id": "1", "title": "Roadmap — Kate", "app": "org.kde.kate", "windowClass": "kate", "active": true},
                    {"id": "2", "title": "~/Projects : fish — Konsole", "app": "org.kde.konsole", "windowClass": "konsole", "desktop": "Desktop 2"},
                    {"id": "3", "title": "Downloads", "app": "org.kde.dolphin", "windowClass": "dolphin", "minimized": true}])"_s);
            }
        }
        QCOMPARE(deck()->viewKeyName(2), u"~/Projects : fish"_s);
        // Another app comes to the front, and with it another profile.
        controller->addProfileApp(other, u"org.kde.konsole"_s);
        controller->setActiveApp(u"org.kde.konsole"_s, u"konsole"_s);
        QCOMPARE(controller->profileId(), other);
        QVERIFY(deck()->hasView());
        QCOMPARE(deck()->viewKeyName(2), u"~/Projects : fish"_s);
        shot(u"windows"_s);
        click(u"key0"_s);
        type(u""_s);
        controller->actions()->setFilterText(u"deck app"_s);
        QCOMPARE(controller->actions()->rowCount(), 6); // with their categories
        shot(u"deck-app-tag"_s);
    }

    void navigationSide()
    {
        decks->addVirtualDeck();
        controller->assign(4, u"kachel.folder"_s);
        controller->assign(5, u"kachel.taskmanager"_s);
        controller->showSettings(u"deck"_s);
        QTRY_VERIFY(settingsWindow() && settingsWindow()->isVisible());
        QTest::qWait(200);
        shot(u"settings-navigation"_s, settingsWindow());
        QQuickItem *side = item(u"navigationSide"_s);
        QVERIFY(side);
        QCOMPARE(side->property("currentIndex").toInt(), 0);
        QVERIFY(QMetaObject::invokeMethod(side, "activated", Q_ARG(int, 1)));
        QVERIFY(deck()->navigationRight());
        QCOMPARE(side->property("currentIndex").toInt(), 1);
        settingsWindow()->close();
        controller->openKey(4);
        QVERIFY(controller->inFolder());
        QCOMPARE(deck()->instance(7)->action, QString(CoreActions::Back));
        deck()->tap(7);
        QVERIFY(!controller->inFolder());
        controller->openKey(5);
        QCOMPARE(deck()->viewKeyName(7), u"Back"_s);
        QTest::qWait(3000);
        shot(u"task-manager-right"_s);
        click(u"key7"_s);
        QVERIFY(!deck()->hasView());
    }

    void deckAppsNeedRoom_data()
    {
        QTest::addColumn<bool>("fits");
        for (const auto &[model, fits] : {std::pair("xl", true), std::pair("plus-xl", true), std::pair("mk2", true), std::pair("original", true), std::pair("mini", false), std::pair("neo", false), std::pair("plus", false), std::pair("pedal", false)}) {
            QTest::newRow(model) << fits;
        }
    }

    void deckAppsNeedRoom()
    {
        QFETCH(const bool, fits);
        const QString model = QString::fromUtf8(QTest::currentDataTag());
        decks->addVirtualDeck(model);
        QCOMPARE(controller->fitsDeckApps(), fits);
        QCOMPARE(controller->canAssign(1, u"kachel.mixer"_s), fits);
        QVERIFY(controller->canAssign(1, u"kachel.multi"_s) || model == "pedal"_L1);
        for (const QString &app : {u"kachel.mixer"_s, u"kachel.windows"_s, u"kachel.taskmanager"_s}) {
            controller->assign(1, app);
            QCOMPARE(deck()->instance(1) != nullptr, fits);
            if (!fits) {
                // It came with an imported profile, say. It stays, but does not open.
                Profile profile = deck()->profile();
                ActionInstance key;
                key.context = u"brought-"_s + app;
                key.action = app;
                key.appearance.append(KeyAppearance());
                profile.pages.first().keys.insert(1, key);
                deck()->importProfiles({profile});
                controller->switchProfile(deck()->profiles().last().id);
                QVERIFY(deck()->instance(1));
                controller->openKey(1);
                deck()->tap(1);
                QVERIFY(!deck()->hasView());
                controller->editor()->setKey(1);
                QTest::qWait(50);
                shot(u"deck-app-"_s + model);
            } else {
                controller->openKey(1);
                QVERIFY(deck()->hasView());
                deck()->closeView();
            }
            controller->clearKey(1);
        }
    }

    void unplugWithDeckApp()
    {
        decks->addVirtualDeck();
        controller->assign(4, u"kachel.mixer"_s);
        controller->openKey(4);
        static_cast<FakeDevice *>(deck()->device())->press(17); // and it is never released
        QTRY_VERIFY(mixer.levels[AudioMixer::Output].percent <= 35);
        Q_EMIT deck()->device()->disconnected();
        QTRY_VERIFY(!controller->hasDeck());
        const int percent = mixer.levels[AudioMixer::Output].percent;
        QTest::qWait(700);
        QCOMPARE(mixer.levels[AudioMixer::Output].percent, percent);

        decks->addVirtualDeck();
        controller->assign(5, u"kachel.windows"_s);
        controller->openKey(5);
        const auto apps = [this] {
            qsizetype count = 0;
            for (const ActionBackend *backend : registry->backends()) {
                count += backend->findChildren<DeckApp *>().size();
            }
            return count;
        };
        QTRY_COMPARE(apps(), 1);
        Q_EMIT deck()->device()->disconnected();
        QTRY_VERIFY(!controller->hasDeck());
        QTRY_COMPARE(apps(), 0);
    }

    void taskManagerOnSmallDeck()
    {
        Statistics statistics;
        if (!statistics.start()) {
            QSKIP("ksystemstats is not installed");
        }
        decks->addVirtualDeck(u"mk2"_s);
        controller->assign(9, u"kachel.taskmanager"_s);
        controller->openKey(9);
        QTest::qWait(500);
        QCOMPARE(deck()->viewKeyName(10), u"Scroll Down"_s);
        click(u"key10"_s);
        QVERIFY(!deck()->viewKeyName(1).startsWith("CPU"_L1));
        click(u"key1"_s); // a program
        QCOMPARE(deck()->viewKeyName(2), u"CPU"_s);
        QCOMPARE(deck()->viewKeyName(12), u"Disk"_s);
        QVERIFY(deck()->viewKeyName(5).isEmpty() && deck()->viewKeyName(10).isEmpty()); // all fits
        click(u"key0"_s);
        QVERIFY(!deck()->viewKeyName(1).startsWith("CPU"_L1)); // where it was
        click(u"key5"_s);
        QVERIFY(deck()->viewKeyName(1).startsWith("CPU"_L1));
        shot(u"task-manager-small-first"_s);
        click(u"key6"_s);
        QTRY_VERIFY(deck()->viewKeyName(1).startsWith("Read"_L1));
        QTest::qWait(2500);
        shot(u"task-manager-small"_s);
    }

    void dials()
    {
        decks->addVirtualDeck(u"plus"_s);
        QVERIFY(item(u"key7"_s));
        const auto lists = [this](const QString &uuid) {
            const ActionListModel *actions = controller->actions();
            for (int row = 0; row < actions->rowCount(); ++row) {
                if (actions->index(row).data(ActionListModel::UuidRole) == uuid) {
                    return true;
                }
            }
            return false;
        };
        QVERIFY(lists(u"kachel.website"_s) && !lists(CoreActions::Dial));
        drag(u"action:kachel.website"_s, u"dial1"_s); // made for keys
        QVERIFY(!deck()->instance(DeckSlot::FirstDial + 1));
        click(u"dial1"_s);
        QCOMPARE(controller->editor()->key(), DeckSlot::FirstDial + 1);
        QVERIFY(!lists(u"kachel.website"_s) && lists(CoreActions::Dial));
        drag(u"action:kachel.volume"_s, u"dial0"_s);
        QCOMPARE(deck()->instance(DeckSlot::FirstDial)->action, u"kachel.volume"_s);
        QTest::qWait(500);
        shot(u"dial-volume"_s);
        drag(u"action:kachel.brightness"_s, u"dial2"_s);
        drag(u"dial2"_s, u"dial3"_s);
        QVERIFY(!deck()->instance(DeckSlot::FirstDial + 2) && deck()->instance(DeckSlot::FirstDial + 3));
        drag(u"dial3"_s, u"key2"_s); // this one works on both
        QCOMPARE(deck()->instance(2)->action, u"kachel.brightness"_s);
        controller->move(2, DeckSlot::FirstDial + 3);

        click(u"dial1"_s);
        drag(u"action:kachel.dial"_s, u"dial1"_s);
        controller->openKey(DeckSlot::FirstDial + 1);
        QVERIFY(controller->editor()->stepsOpen());
        QCOMPARE(controller->editor()->lanes().size(), 4);
        QVERIFY(lists(u"kachel.website"_s));
        drag(u"action:kachel.website"_s, u"laneDrop2"_s);
        QCOMPARE(deck()->instance(DeckSlot::FirstDial + 1)->steps.first().lane, 2);
        shot(u"dial-actions"_s);
        click(u"closeSteps"_s);
        QTest::keyClick(window, Qt::Key_Escape);
        click(u"key3"_s);
        QCOMPARE(controller->editor()->key(), 3);
        QVERIFY(lists(u"kachel.website"_s));
        shot(u"dials"_s);
    }

    void otherDecks()
    {
        for (const QString &model : FakeDevice::models()) {
            decks->addVirtualDeck(model);
            controller->setDeckIndex(int(decks->decks().size()) - 1);
            controller->assign(0, u"kachel.website"_s);
            QTest::qWait(100);
            shot(u"deck-"_s + model);
        }
        controller->setDeckIndex(int(FakeDevice::models().indexOf(u"pedal"_s)));
        QCOMPARE(controller->keys()->rowCount(), 3);
        controller->showSettings(u"deck"_s);
        QTRY_VERIFY(settingsWindow() && settingsWindow()->isVisible());
        QTest::qWait(200);
        shot(u"deck-pedal-settings"_s, settingsWindow());
    }

    void iconLibrary()
    {
        controller->icons()->library()->setFolders(dir->filePath(u"packs"_s), {QStringLiteral(TEST_PACKS)});
        decks->addVirtualDeck();
        controller->assign(0, u"kachel.website"_s);
        click(u"key0"_s);
        click(u"keyPicture"_s);
        QTest::qWait(300);
        click(u"openIconLibrary"_s);
        QTest::qWait(700);
        const IconModel *icons = controller->icons();
        QVERIFY(icons->rowCount() > 5000);
        QCOMPARE(item(u"iconPack"_s)->property("displayText").toString(), u"Tabler Icons"_s);
        shot(u"icon-library"_s);
        type(u"rocket"_s);
        QTRY_VERIFY(icons->rowCount() > 0 && icons->rowCount() < 50);
        QCOMPARE(icons->index(0).data(IconModel::NameRole).toString(), u"Rocket"_s);
        QTest::qWait(300);
        shot(u"icon-library-search"_s);
        const QImage before = deck()->render(0, 96);
        click(u"icon0"_s);
        QTRY_VERIFY(deck()->render(0, 96) != before);
        const QString used = deck()->instance(0)->appearance.first().image;
        QVERIFY(used.startsWith(store->directory()) && used.endsWith(".svg"_L1));
        QTest::qWait(300);
        shot(u"icon-library-used"_s);
        controller->undo();
        QCOMPARE(deck()->render(0, 96), before);

        // One of the user, with the same content under another name
        QVERIFY(!controller->addIconPack(QUrl::fromLocalFile(scriptedPlugin())));
        QVERIFY(!controller->importReport().isEmpty());
        controller->dismissImportReport();
        QVERIFY(controller->icons()->packs().first().toMap()[u"own"_s] == false);
        QVERIFY(controller->addIconPack(QUrl::fromLocalFile(QStringLiteral(TEST_PACKS "/io.tabler.icons.streamDeckIconPack"))));
        QCOMPARE(controller->icons()->packs().size(), 1);
        QVERIFY(controller->icons()->packs().first().toMap()[u"own"_s].toBool());
        QTest::qWait(300);
        controller->dismissImportReport();
        controller->icons()->remove(u"io.tabler.icons"_s);
        QVERIFY(controller->icons()->packs().first().toMap()[u"own"_s] == false);
        // Others, for looking at them
        const QString sample = qEnvironmentVariable("KACHEL_SAMPLE_PACK");
        if (!sample.isEmpty()) {
            QVERIFY(controller->addIconPack(QUrl::fromLocalFile(sample)));
            controller->dismissImportReport();
            QTest::qWait(300);
            click(u"keyPicture"_s);
            QTest::qWait(300);
            click(u"openIconLibrary"_s);
            QTest::qWait(900);
            shot(u"icon-library-sample"_s);
        }
    }

    /** Only what is in the window. That it never gets the keyboard is up to the compositor. */
    void screenDeck()
    {
        decks->addVirtualDeck(u"plus"_s);
        controller->assign(0, u"kachel.page.next"_s);
        controller->addPage();
        controller->goToPage(controller->pages().first());
        controller->assign(1000, u"kachel.brightness"_s);
        window->hide();
        engine->setInitialProperties({{u"place"_s, QVariant::fromValue(static_cast<QObject *>(this))}});
        engine->loadFromModule("org.kachel.ui", "ScreenDeck");
        auto *screen = qobject_cast<QQuickWindow *>(engine->rootObjects().last());
        QVERIFY(screen && screen != window);
        screen->show();
        QTest::qWait(300);
        QVERIFY(controller->onScreen());
        screen->grabWindow().save(qEnvironmentVariable("KACHEL_SHOTS") + "/screen-deck.png"_L1);

        QTest::mousePress(screen, Qt::LeftButton, {}, center(u"screenKey0"_s));
        QTest::mouseRelease(screen, Qt::LeftButton, {}, center(u"screenKey0"_s));
        QTRY_COMPARE(controller->pageId(), controller->pages().last());
        controller->goToPage(controller->pages().first());
        const int before = controller->brightness();
        const QPoint dial = center(u"screenDial0"_s);
        QWheelEvent wheel(dial, screen->mapToGlobal(dial), {}, {0, -240}, {}, {}, Qt::NoScrollPhase, false);
        QApplication::sendEvent(screen, &wheel);
        QTRY_VERIFY(controller->brightness() < before);
        delete screen;
    }

    void exportForElgato()
    {
        decks->addVirtualDeck(u"plus"_s);
        controller->assign(0, u"kachel.website"_s);
        controller->editor()->setKey(0);
        controller->editor()->setSettings({{u"url"_s, u"https://kde.org"_s}});
        controller->editor()->setImageIcon(u"tabler-music"_s);
        controller->assign(1, u"kachel.taskmanager"_s);
        controller->assign(DeckSlot::FirstDial, u"kachel.volume"_s);
        const QString id = controller->profileId();
        QVERIFY(controller->exportName(id, true).endsWith(".streamDeckProfile"_L1));
        const QUrl file = QUrl::fromLocalFile(dir->filePath(u"out.streamDeckProfile"_s));
        QVERIFY(controller->exportForElgato(id, file));
        const QStringList notes = controller->importReport()[u"notes"_s].toStringList();
        QCOMPARE(notes.size(), 2);
        QTest::qWait(300);
        shot(u"export-elgato"_s);
        controller->dismissImportReport();
        controller->importProfiles(file);
        QVERIFY(controller->profileId() != id);
        QCOMPARE(deck()->instance(0)->settings["url"_L1].toString(), u"https://kde.org"_s);
        const QImage picture(deck()->instance(0)->appearance.first().image);
        QCOMPARE(picture.size(), QSize(288, 288));
        QVERIFY(!deck()->instance(1));
        controller->dismissImportReport();
        QVERIFY(!controller->exportForElgato(id, QUrl(u"file:///proc/nowhere/a.streamDeckProfile"_s)));
    }

    void autostart()
    {
        decks->addVirtualDeck();
        const QString path = qEnvironmentVariable("XDG_CONFIG_HOME") + "/autostart/org.kachel.kachel.desktop"_L1;
        QVERIFY(path.contains("tests"_L1));
        QFile::remove(path);
        QVERIFY(!App::autostart());
        click(u"menuButton"_s);
        click(u"autostartItem"_s);
        QTRY_VERIFY(App::autostart());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray text = file.readAll();
        QVERIFY2(text.contains("Exec=" + QCoreApplication::applicationFilePath().toUtf8() + " --background\n"), text.constData());
        QVERIFY(item(u"autostartItem"_s)->property("checked").toBool());
        shot(u"settings-general"_s, settingsWindow());
        click(u"autostartItem"_s);
        QTRY_VERIFY(!App::autostart());
        QVERIFY(!file.exists());
    }

    void deckSettings()
    {
        controller->showSettings(u"screensaver"_s); // without a deck there is only a hint
        QTRY_VERIFY(settingsWindow()->isVisible());
        shot(u"settings-no-deck"_s, settingsWindow());
        decks->addVirtualDeck();
        auto *device = static_cast<FakeDevice *>(deck()->device());
        shot(u"settings-screensaver-dark"_s, settingsWindow());

        click(u"screensaverLocked"_s);
        QVERIFY(deck()->screensaver().whenLocked);
        QMetaObject::invokeMethod(item(u"screensaverDelay"_s), "activated", Q_ARG(int, 3));
        QCOMPARE(deck()->screensaver().minutes, 5);
        QCOMPARE(item(u"screensaverDelay"_s)->property("currentIndex").toInt(), 3);
        controller->options()->setScreensaverMinutes(7);
        QCOMPARE(item(u"screensaverDelay"_s)->property("displayText").toString(), u"After 7 minutes"_s);

        QImage picture(1600, 1200, QImage::Format_RGB32);
        QPainter painter(&picture);
        QLinearGradient gradient(0, 0, 1600, 1200);
        gradient.setColorAt(0, QColor(0x1b, 0x2a, 0x6b));
        gradient.setColorAt(1, QColor(0xe0, 0x6c, 0x9f));
        painter.fillRect(picture.rect(), gradient);
        painter.end();
        const QString path = dir->filePath(u"sunset.png"_s);
        QVERIFY(picture.save(path));
        QVERIFY(controller->options()->chooseScreensaverPicture(QUrl::fromLocalFile(path)));
        QVERIFY(deck()->screensaver().picture.startsWith(dir->path() + "/images/"_L1)); // a copy
        QVERIFY(!controller->options()->chooseScreensaverPicture(QUrl::fromLocalFile(scriptedPlugin())));
        QVERIFY(!deck()->screensaver().picture.isEmpty());
        QTRY_COMPARE(item(u"screensaverPicturePreview"_s)->property("status").toInt(), 1);
        shot(u"settings-screensaver"_s, settingsWindow());
        click(u"screensaverPreview"_s);
        QVERIFY(deck()->isAsleep());
        QCOMPARE(device->screenImage().size(), QSize(1024, 600));
        QVERIFY(!item(u"screensaverPreview"_s)->isEnabled());
        device->press(0);
        QVERIFY(!deck()->isAsleep());
        QTRY_VERIFY(item(u"screensaverPreview"_s)->isEnabled());

        click(u"settings:deck"_s);
        QVERIFY(item(u"brightnessSlider"_s));
        QVERIFY(controller->options()->chooseExitPicture(QUrl::fromLocalFile(path)));
        QVERIFY(!device->exitImage().isNull());
        shot(u"settings-deck"_s, settingsWindow());
        click(u"exitPictureRemove"_s);
        QVERIFY(deck()->exitPicture().isEmpty());
        QVERIFY(device->exitImage().isNull());
        click(u"settings:about"_s);
        shot(u"settings-about"_s, settingsWindow());

        // Pulling the plug with the settings open
        click(u"settings:screensaver"_s);
        Q_EMIT device->disconnected();
        QTRY_VERIFY(!controller->hasDeck());
        QTest::qWait(100);
        QTest::keyClick(settingsWindow(), Qt::Key_Escape);
        QTRY_VERIFY(!settingsWindow()->isVisible());
    }

    void importProfile()
    {
        decks->addVirtualDeck();
        const QUrl file = QUrl::fromLocalFile(QStringLiteral(TEST_PLUGINS "/dev.kachel.scripted.sdPlugin/profiles/bundled.streamDeckProfile"));
        controller->importProfiles(file);
        QCOMPARE(controller->profileName(), u"Bundled"_s);
        QCOMPARE(controller->pages().size(), 2);
        const QVariantMap report = controller->importReport();
        QVERIFY2(report[u"text"_s].toString().contains(u"2 keys"_s), qPrintable(report[u"text"_s].toString()));
        QCOMPARE(report[u"notes"_s].toStringList().size(), 1);
        QTest::qWait(300);
        shot(u"import-profile"_s);
        controller->dismissImportReport();
        controller->importProfiles(file);
        QCOMPARE(controller->profileName(), u"Bundled (2)"_s);
        QCOMPARE(controller->profiles().size(), 3);
        controller->importProfiles(QUrl::fromLocalFile(scriptedPlugin()));
        QCOMPARE(controller->profiles().size(), 3);
        QVERIFY(controller->importReport()[u"notes"_s].toStringList().isEmpty());
        QTest::qWait(300);
        // The files of others, for looking at the result.
        const QString sample = qEnvironmentVariable("KACHEL_SAMPLE_PROFILE");
        if (!sample.isEmpty()) {
            controller->importProfiles(QUrl::fromLocalFile(sample));
            QTest::qWait(300);
            shot(u"import-sample-report"_s);
            controller->dismissImportReport();
            QTest::qWait(400);
            shot(u"import-sample"_s);
        }
    }

    void installPlugin()
    {
        decks->addVirtualDeck();
        click(u"pluginsButton"_s);
        QVERIFY(item(u"pluginList"_s));
        shot(u"plugins-empty"_s, settingsWindow());
        controller->plugins()->open(QUrl::fromLocalFile(scriptedPlugin()));
        QTest::qWait(300);
        shot(u"plugins-install"_s, settingsWindow());
        QVERIFY(plugins->plugins().isEmpty()); // not before the user agrees
        controller->plugins()->installCandidate();
        QTRY_COMPARE(plugins->plugins().size(), 1);
        QVERIFY(controller->plugins()->candidate().isEmpty());
        QVERIFY(item(u"plugin:dev.kachel.scripted"_s));
        QTRY_COMPARE(plugins->plugins().first()->status(), PluginBackend::Status::Running);
        QTest::qWait(300);
        shot(u"plugins-installed"_s, settingsWindow());
        controller->plugins()->remove(u"dev.kachel.scripted"_s);
        QTRY_VERIFY(controller->plugins()->installed().isEmpty());

        QFile broken(dir->filePath(u"broken.streamDeckPlugin"_s));
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("nonsense") > 0);
        broken.close();
        controller->plugins()->open(QUrl::fromLocalFile(broken.fileName()));
        QVERIFY(controller->plugins()->candidate().isEmpty());
        QVERIFY(!controller->plugins()->failure().isEmpty());
        QTest::qWait(300);
        shot(u"plugins-failure"_s, settingsWindow());

        // Deck apps are only for Kachel, and so are the files with them.
        const auto pack = [this](const QString &name) {
            const QString file = dir->filePath(name);
            QProcess::execute(u"bsdtar"_s, {u"--format"_s, u"zip"_s, u"-cf"_s, file, u"-C"_s, QStringLiteral(TEST_PLUGINS), u"dev.kachel.deckapp.sdPlugin"_s});
            return QUrl::fromLocalFile(file);
        };
        const QUrl wrong = pack(u"apps.streamDeckPlugin"_s);
        QVERIFY(PluginPanel::isPluginFile(wrong));
        controller->plugins()->open(wrong);
        QVERIFY(controller->plugins()->candidate().isEmpty());
        QCOMPARE(controller->plugins()->failure()[u"title"_s].toString(), u"Wrong File Type"_s);
        QTest::qWait(300);
        shot(u"plugins-wrong-type"_s, settingsWindow());
        const QUrl right = pack(u"apps.kachelPlugin"_s);
        QVERIFY(PluginPanel::isPluginFile(right));
        controller->plugins()->open(right);
        QVERIFY(controller->plugins()->failure().isEmpty());
        QVERIFY(!controller->plugins()->candidate().isEmpty());
        controller->plugins()->dismiss();
    }

    void settingsPageFollowsKey()
    {
        decks->addVirtualDeck();
        installScriptedPlugin();
        QVERIFY(deck()->assign(0, u"dev.kachel.scripted.one"_s));
        QVERIFY(deck()->assign(1, u"dev.kachel.scripted.one"_s));
        deck()->setSettings(0, {{u"name"_s, u"first"_s}});
        deck()->setSettings(1, {{u"name"_s, u"second"_s}});
        const QString first = deck()->instance(0)->context;
        const QString second = deck()->instance(1)->context;

        click(u"key0"_s);
        QTRY_COMPARE_WITH_TIMEOUT(fromPages(first).size(), 1, 20000);
        QCOMPARE(fromPages(first).first()["settings"_L1].toObject()["name"_L1], u"first"_s);
        shot(u"settings-page"_s);
        const auto color = [this](const QString &name) {
            return QColor(runInPage(u"getComputedStyle(document.documentElement).getPropertyValue('--kachel-%1').trim()"_s.arg(name)).toString());
        };
        // Those of a disabled window would be much closer to each other.
        QTRY_COMPARE_GT(std::abs(color(u"text"_s).lightness() - color(u"background"_s).lightness()), 150);

        // A plugin that updates its key all the time must not disturb the page.
        for (int i = 0; i < 30; ++i) {
            Q_EMIT plugins->plugins().first()->titleRequested(first, QString::number(i), -1);
            QTest::qWait(5);
        }
        QTest::qWait(200);
        QCOMPARE(fromPages(first).size(), 1);

        // Another key with the same action gets a page of its own.
        click(u"key1"_s);
        QTRY_COMPARE_WITH_TIMEOUT(fromPages(second).size(), 1, 10000);
        QCOMPARE(fromPages(second).first()["settings"_L1].toObject()["name"_L1], u"second"_s);

        // Type into the page like a user would.
        const QVariantList field = runInPage(u"(() => { const r = document.getElementById('name').getBoundingClientRect(); return [r.x + r.width - 5, r.y + r.height / 2]; })()"_s).toList();
        QCOMPARE(field.size(), 2);
        const QPoint spot = item(u"pluginPage"_s)->mapToScene(QPointF(field[0].toReal(), field[1].toReal())).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, {}, spot);
        QTRY_COMPARE(runInPage(u"document.activeElement.id"_s).toString(), u"name"_s);
        QTest::keyClick(window, Qt::Key_X);
        QTRY_COMPARE(deck()->instance(1)->settings["name"_L1].toString(), u"secondx"_s);
        QCOMPARE(deck()->instance(0)->settings["name"_L1].toString(), u"first"_s);

        // Chosen files report their full path.
        QCOMPARE(runInPage(uR"((() => {
            const input = document.createElement("input");
            input.type = "file";
            const data = new DataTransfer();
            data.items.add(new File(["x"], "a b.png"));
            input.files = data.files;
            const before = input.value;
            kachelChosenFiles["a b.png"] = "/home/me/a b.png";
            return before + "|" + input.value;
        })())"_s)
                     .toString(),
                 u"C:\\fakepath\\a b.png|C:\\fakepath\\%2Fhome%2Fme%2Fa%20b.png"_s);

        // A key without a page, then back.
        click(u"key9"_s);
        QTest::qWait(100);
        click(u"key0"_s);
        QTRY_COMPARE_WITH_TIMEOUT(fromPages(first).size(), 2, 10000);
    }

    /** Not run by default: set KACHEL_REAL_PLUGINS to a folder with plugin files. */
    void realPlugins()
    {
        const QDir folder(qEnvironmentVariable("KACHEL_REAL_PLUGINS"));
        if (qEnvironmentVariableIsEmpty("KACHEL_REAL_PLUGINS")) {
            QSKIP("KACHEL_REAL_PLUGINS is not set");
        }
        decks->addVirtualDeck();
        const QFileInfoList files = folder.entryInfoList({u"*.kachelPlugin"_s, u"*.streamDeckPlugin"_s}, QDir::Files);
        int key = 0;
        for (const QFileInfo &file : files) {
            const PluginPackage package = PluginInstaller::inspect(file.filePath());
            qInfo() << file.fileName() << package.error << package.detail << "foreign parts:" << package.foreignParts;
            if (package.error != PluginPackage::Error::None) {
                continue;
            }
            QVERIFY(plugins->install(package));
            for (const ActionDefinition &action : package.manifest.actions) {
                if (action.supportsKeys && key < deck()->device()->keyCount()) {
                    QVERIFY(deck()->assign(key++, action.uuid));
                }
            }
        }
        QTest::qWait(3000);
        shot(u"real-before"_s);
        auto *device = static_cast<FakeDevice *>(deck()->device());
        for (int i = 0; i < key; ++i) {
            const QImage before = device->keyImage(i);
            device->press(i);
            QTest::qWait(50);
            device->release(i);
            QTest::qWait(700);
            qInfo() << i << deck()->instance(i)->action << (device->keyImage(i) == before ? "same picture" : "picture changed");
        }
        shot(u"real-after"_s);
        for (int i = 0; i < key; ++i) {
            controller->editor()->setKey(i);
            if (controller->editor()->settingsPage().isEmpty()) {
                continue;
            }
            QTest::qWait(100);
            shot(u"real-page-%1"_s.arg(i));
        }
        for (const PluginBackend *plugin : plugins->plugins()) {
            qInfo() << plugin->manifest().uuid << plugin->status() << plugin->problem();
            QCOMPARE(plugin->status(), PluginBackend::Status::Running);
        }
    }

    void categories()
    {
        decks->addVirtualDeck();
        ActionListModel *actions = controller->actions();
        const auto backends = registry->backends();
        for (const ActionBackend *backend : backends) {
            actions->setExpanded(backend->id(), false);
        }
        QCOMPARE(actions->rowCount(), backends.size());
        QTest::qWait(100);
        shot(u"categories"_s);
        click(u"category:kachel.media"_s);
        QCOMPARE(actions->rowCount(), backends.size() + 4);
        drag(u"action:kachel.volume"_s, u"key0"_s);
        QVERIFY(deck()->instance(0));
        actions->setFilterText(u"cpu load"_s);
        QCOMPARE(actions->rowCount(), 0);
        actions->setFilterText(u"hotkey"_s); // opens what it finds
        QCOMPARE(actions->rowCount(), 3);
        actions->setFilterText({});
        QCOMPARE(actions->rowCount(), backends.size() + 4);
        click(u"category:kachel.media"_s);
        QCOMPARE(actions->rowCount(), backends.size());
    }

    void switchProfiles()
    {
        decks->addVirtualDeck();
        controller->createProfile(u"Second"_s);
        QCOMPARE(controller->profileName(), u"Second"_s);
        click(u"profileBox"_s);
        QTest::qWait(300);
        shot(u"profile-menu"_s);
        click(u"profile:Default"_s);
        QTRY_COMPARE(controller->profileName(), u"Default"_s);
    }

    void manageProfiles()
    {
        decks->addVirtualDeck();
        const auto names = [this] {
            QStringList names;
            for (const Profile &profile : deck()->profiles()) {
                names.append(profile.name);
            }
            return names;
        };
        const QString first = controller->profileId();
        deck()->assign(3, u"kachel.website"_s);
        controller->createProfile(u"Video"_s);
        const QString video = controller->profileId();
        controller->addProfileApp(video, u"org.example.video"_s);
        controller->duplicateProfile(video);
        QCOMPARE(names(), (QStringList{u"Default"_s, u"Video"_s, u"Video (2)"_s}));
        QCOMPARE(controller->profileId(), video);

        controller->showSettings(u"profiles"_s);
        QVERIFY(item(u"profileRow:Video"_s));
        QTest::qWait(200);
        shot(u"settings-profiles"_s, settingsWindow());
        click(u"moveDown:Default"_s);
        QCOMPARE(names(), (QStringList{u"Video"_s, u"Default"_s, u"Video (2)"_s}));
        QVERIFY(!item(u"moveUp:Video"_s)->isEnabled());
        QVERIFY(!item(u"moveDown:Video (2)"_s)->isEnabled());
        click(u"more:Default"_s); // not the one on the deck
        QTest::qWait(300);
        shot(u"settings-profile-menu"_s, settingsWindow());
        click(u"deleteProfile"_s);
        QTRY_COMPARE(names(), (QStringList{u"Video"_s, u"Video (2)"_s}));
        QCOMPARE(controller->deletedProfiles().size(), 1);
        QTest::qWait(400);
        shot(u"settings-profiles-deleted"_s, settingsWindow());
        click(u"restore:Default"_s);
        QTRY_COMPARE(names(), (QStringList{u"Video"_s, u"Default"_s, u"Video (2)"_s}));
        QCOMPARE(deck()->profiles().at(1).id, first);
        QCOMPARE(deck()->profiles().at(1).pages.first().keys.size(), 1);
        QVERIFY(controller->deletedProfiles().isEmpty());

        // Deleting the one on the deck, and thinking better of it
        QCOMPARE(controller->profileId(), video);
        click(u"more:Video"_s);
        QTest::qWait(300);
        click(u"deleteProfile"_s);
        QTRY_COMPARE(names().size(), 2);
        QVERIFY(controller->profileId() != video);
        QTest::qWait(500);
        QQuickItem *undo = nullptr;
        const auto search = [&undo](auto &&self, QQuickItem *parent) -> void {
            if (parent->isVisible() && parent->property("text").toString() == u"Undo"_s && parent->inherits("QQuickAbstractButton")) {
                undo = parent;
            }
            const auto children = parent->childItems();
            for (QQuickItem *child : children) {
                self(self, child);
            }
        };
        search(search, settingsWindow()->contentItem());
        QVERIFY(undo);
        QMetaObject::invokeMethod(undo, "clicked");
        QTRY_COMPARE(controller->profileId(), video);
        QCOMPARE(names(), (QStringList{u"Video"_s, u"Default"_s, u"Video (2)"_s}));

        // A backup and back again
        const QUrl backup = QUrl::fromLocalFile(dir->filePath(u"all"_s));
        QVERIFY(controller->exportProfiles({}, backup));
        QVERIFY(!controller->exportProfiles({}, backup)); // would silently replace another file than the chosen one
        controller->dismissImportReport();
        const QUrl written = QUrl::fromLocalFile(dir->filePath(u"all.kachelProfile"_s));
        QVERIFY(App::isProfileFile(written));
        controller->importProfiles(written);
        QCOMPARE(names().mid(3), (QStringList{u"Video (3)"_s, u"Default (2)"_s, u"Video (2) (2)"_s}));
        QCOMPARE(controller->profileName(), u"Video (3)"_s);
        QVERIFY(controller->importReport()[u"notes"_s].toStringList().isEmpty());
        controller->dismissImportReport();
        QVERIFY(!controller->exportProfiles(first, QUrl(u"file:///proc/nowhere/a.kachelProfile"_s)));
        QVERIFY(!controller->importReport().isEmpty());
        controller->renameProfile(first, u"a/b"_s);
        QCOMPARE(controller->exportName(first), u"a-b.kachelProfile"_s);
    }

    void pagesAndSearch()
    {
        decks->addVirtualDeck();
        click(u"addPage"_s);
        QCOMPARE(controller->pages().size(), 2);
        click(u"actionSearch"_s);
        for (const char c : {'w', 'e', 'b'}) {
            QTest::keyClick(window, c);
        }
        QTRY_COMPARE(controller->actions()->rowCount(), 2); // the category and the action
    }
};

int main(int argc, char **argv)
{
    QtWebEngineQuick::initialize();
    QApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("kachel");
    QQuickStyle::setStyle(u"org.kde.desktop"_s);
    TestUi test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_ui.moc"
