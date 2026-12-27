// SPDX-License-Identifier: GPL-3.0-or-later
// Runs real plugin programs from tests/plugins against a simulated deck.
#include "actions/multiactions.h"
#include "core/actionregistry.h"
#include "core/coreactions.h"
#include "core/deckmanager.h"
#include "device/fakedevice.h"
#include "pluginhost/pluginhost.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QSignalSpy>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QWebSocket>

#include <csignal>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
const QString One = u"dev.kachel.scripted.one"_s;
const QString Two = u"dev.kachel.scripted.two"_s;
const QString App = u"dev.kachel.deckapp.app"_s;

/** A command that fills the deck app with these keys. */
QJsonObject fill(const QString &page, const QJsonArray &keys, bool back = false)
{
    return {{u"event"_s, u"setDeckApp"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"page"_s, page}, {u"back"_s, back}, {u"keys"_s, keys}}}};
}
QJsonArray some(const QString &name, int count)
{
    QJsonArray keys;
    for (int i = 0; i < count; ++i) {
        keys.append(QJsonObject{{u"id"_s, name + QString::number(i)}, {u"title"_s, name + QString::number(i)}});
    }
    return keys;
}

void copyFolder(const QString &from, const QString &to)
{
    QDir().mkpath(to);
    const QFileInfoList entries = QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        const QString target = to + u'/' + entry.fileName();
        entry.isDir() ? copyFolder(entry.filePath(), target) : void(QFile::copy(entry.filePath(), target));
    }
}
}

class TestPluginHost : public QObject
{
    Q_OBJECT

    // Destroyed from the bottom up, as in the app.
    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<ProfileStore> store;
    std::unique_ptr<ActionRegistry> registry;
    std::unique_ptr<PluginHost> host;
    std::unique_ptr<DeckManager> decks;
    QString folder; ///< of the plugin that writes down what it gets

    DeckController *deck() const
    {
        return decks->decks().value(0);
    }
    FakeDevice *device() const
    {
        return static_cast<FakeDevice *>(deck()->device());
    }
    PluginBackend *plugin() const
    {
        return host->plugins().value(0);
    }

    void setUp(const QString &name = u"dev.kachel.scripted"_s)
    {
        folder = dir->filePath(u"plugins/"_s + name + ".sdPlugin"_L1);
        copyFolder(QStringLiteral(TEST_PLUGINS "/") + name + ".sdPlugin"_L1, folder);
        createHost();
    }

    void createHost()
    {
        registry = std::make_unique<ActionRegistry>();
        host = std::make_unique<PluginHost>(registry.get(), PluginHost::Paths{dir->filePath(u"plugins"_s), dir->filePath(u"settings"_s), dir->filePath(u"logs"_s), QStringLiteral(WEB_HOST)});
        host->setRestartDelays({50ms, 50ms});
        host->load();
        decks = std::make_unique<DeckManager>(store.get(), registry.get());
        host->setDecks(decks.get());
    }

    void tearDown()
    {
        decks.reset();
        host.reset();
        registry.reset();
    }

    /** Everything the plugin got so far. */
    QList<QJsonObject> received() const
    {
        QList<QJsonObject> messages;
        QFile file(folder + "/received.jsonl"_L1);
        if (file.open(QIODevice::ReadOnly)) {
            const auto lines = file.readAll().split('\n');
            for (const QByteArray &line : lines) {
                if (!line.isEmpty()) {
                    messages.append(QJsonDocument::fromJson(line).object());
                }
            }
        }
        return messages;
    }
    QStringList events() const
    {
        QStringList names;
        const auto messages = received();
        for (const QJsonObject &message : messages) {
            names.append(message["event"_L1].toString());
        }
        return names;
    }
    QJsonObject last(const QString &event) const
    {
        const auto messages = received();
        const auto it = std::find_if(messages.rbegin(), messages.rend(), [&event](const QJsonObject &message) {
            return message["event"_L1] == event;
        });
        return it == messages.rend() ? QJsonObject() : *it;
    }
    void tap(int key)
    {
        device()->press(key);
        device()->release(key);
    }
    /** Has the plugin send messages, then waits until it has worked through them. */
    void command(int key, const QJsonArray &send, const QJsonObject &more = {})
    {
        QJsonObject settings = more;
        settings.insert(u"send"_s, send);
        deck()->setSettings(key, settings);
        const qsizetype before = events().count(u"keyUp"_s);
        tap(key);
        QTRY_COMPARE(events().count(u"keyUp"_s), before + 1);
        QTest::qWait(60);
    }

private Q_SLOTS:
    void init()
    {
        if (QStandardPaths::findExecutable(u"node"_s).isEmpty()) {
            QSKIP("Node.js is not installed");
        }
        dir = std::make_unique<QTemporaryDir>();
        store = std::make_unique<ProfileStore>(dir->filePath(u"config"_s));
    }

    void cleanup()
    {
        tearDown();
    }

    void startsWithKeysInPlace()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(9, One));
        const QImage before = device()->keyImage(9);
        host->start();
        QTRY_VERIFY(events().contains(u"titleParametersDidChange"_s));
        QCOMPARE(events(), (QStringList{u"started"_s, u"deviceDidConnect"_s, u"willAppear"_s, u"titleParametersDidChange"_s}));
        const QJsonObject info = received().first()["info"_L1].toObject();
        QCOMPARE(info["devices"_L1].toArray().size(), 1);
        QCOMPARE(info["plugin"_L1].toObject()["uuid"_L1], u"dev.kachel.scripted"_s);
        const QJsonObject payload = last(u"willAppear"_s)["payload"_L1].toObject();
        QCOMPARE(payload["coordinates"_L1].toObject(), (QJsonObject{{u"column"_s, 1}, {u"row"_s, 1}}));
        QTRY_VERIFY(device()->keyImage(9) != before); // it set a title
        QCOMPARE(plugin()->status(), PluginBackend::Status::Running);
        QFile log(plugin()->log().path());
        QVERIFY(log.open(QIODevice::ReadOnly) && log.readAll().contains("scripted plugin says hello"));
    }

    /** Puts the deck app of the plugin on key 0 and opens it. */
    void openApp(const QJsonObject &settings)
    {
        setUp(u"dev.kachel.deckapp"_s);
        decks->addVirtualDeck(u"mk2"_s);
        QVERIFY(deck()->assign(0, App));
        deck()->setSettings(0, settings);
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        tap(0);
    }

    void deckAppMessages()
    {
        const QJsonArray second{QJsonObject{{u"id"_s, u"hold"_s}, {u"hold"_s, true}, {u"name"_s, u"Hold me"_s}}, QJsonValue(), QJsonObject{{u"title"_s, u"label"_s}}};
        openApp({{u"open"_s, QJsonArray{fill(u"list"_s, some(u"a"_s, 15))}},
                 {u"a12"_s, QJsonArray{fill(u"detail"_s, second, true)}},
                 {u"back"_s, QJsonArray{fill(u"list"_s, some(u"a"_s, 15))}},
                 {u"a13"_s, QJsonArray{QJsonObject{{u"event"_s, u"updateDeckAppKeys"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"keys"_s, QJsonArray{QJsonObject{{u"id"_s, u"a13"_s}, {u"title"_s, u"new"_s}}}}}}}}},
                 {u"a14"_s, QJsonArray{QJsonObject{{u"event"_s, u"closeDeckApp"_s}, {u"context"_s, u"$context"_s}}}}});
        QVERIFY(deck()->hasView()); // at once, with the key to go back
        QCOMPARE(deck()->viewKeyName(0), u"Back"_s);
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        QVERIFY(!events().contains(u"keyDown"_s) && !events().contains(u"keyUp"_s));
        const QJsonObject opened = last(u"deckAppDidOpen"_s);
        QCOMPARE(opened["action"_L1], App);
        QCOMPARE(opened["device"_L1], device()->id());
        const QJsonObject payload = opened["payload"_L1].toObject();
        QCOMPARE(payload["version"_L1].toInt(), 1);
        QCOMPARE(payload["size"_L1].toObject(), (QJsonObject{{u"columns"_s, 4}, {u"rows"_s, 3}}));
        QCOMPARE(payload["navigation"_L1].toString(), u"left"_s);
        QVERIFY(payload["settings"_L1].toObject().contains("open"_L1));
        QCOMPARE(received().first()["info"_L1].toObject()["deckApps"_L1].toObject(), (QJsonObject{{u"version"_s, 1}, {u"minor"_s, 1}}));

        tap(10); // scrolls
        QCOMPARE(deck()->viewKeyName(1), u"a12"_s);
        const QImage before = device()->keyImage(2);
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(2), u"new"_s);
        QVERIFY(device()->keyImage(2) != before);
        QCOMPARE(deck()->viewKeyName(1), u"a12"_s);
        tap(1);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Hold me"_s);
        QCOMPARE(deck()->viewKeyName(3), u"label"_s);
        device()->press(1);
        QTRY_VERIFY(events().contains(u"deckAppKeyDown"_s));
        QCOMPARE(last(u"deckAppKeyDown"_s)["payload"_L1].toObject(), (QJsonObject{{u"key"_s, u"hold"_s}}));
        QVERIFY(!events().contains(u"deckAppKeyUp"_s));
        device()->release(1);
        QTRY_COMPARE(last(u"deckAppKeyUp"_s)["payload"_L1].toObject(), (QJsonObject{{u"key"_s, u"hold"_s}}));
        const qsizetype taps = events().count(u"deckAppKeyTap"_s);
        tap(2); // nothing there
        tap(3); // only text
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"a12"_s); // where the user was
        QCOMPARE(last(u"deckAppDidGoBack"_s)["payload"_L1].toObject(), (QJsonObject{{u"page"_s, u"detail"_s}}));
        QCOMPARE(events().count(u"deckAppKeyTap"_s), taps);
        tap(3);
        QTRY_VERIFY(!deck()->hasView());
        QTRY_VERIFY(events().contains(u"deckAppDidClose"_s));

        // Opens anew, and the way back closes the first page without asking.
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        tap(0);
        QVERIFY(!deck()->hasView());
        QTRY_COMPARE(events().count(u"deckAppDidClose"_s), 2);
        QCOMPARE(events().count(u"deckAppDidGoBack"_s), 1);
    }

    void deckAppPopout()
    {
        const auto send = [](const QString &event, const QJsonObject &payload) {
            return QJsonObject{{u"event"_s, event}, {u"context"_s, u"$context"_s}, {u"payload"_s, payload}};
        };
        const QJsonArray keys{QJsonObject{{u"id"_s, u"a"_s}, {u"title"_s, u"a"_s}, {u"longPress"_s, true}}, QJsonObject{{u"id"_s, u"b"_s}, {u"title"_s, u"b"_s}}, QJsonObject{{u"id"_s, u"c"_s}, {u"title"_s, u"c"_s}}, QJsonObject{{u"id"_s, u"d"_s}, {u"title"_s, u"d"_s}}};
        const QJsonArray options{QJsonObject{{u"id"_s, u"x"_s}, {u"title"_s, u"x"_s}}, QJsonObject{{u"id"_s, u"y"_s}, {u"title"_s, u"y"_s}}};
        openApp({{u"open"_s, QJsonArray{fill(u"list"_s, keys)}},
                 {u"long a"_s, QJsonArray{send(u"openDeckAppPopout"_s, {{u"key"_s, u"a"_s}, {u"options"_s, options}})}},
                 {u"x"_s, QJsonArray{send(u"updateDeckAppKeys"_s, {{u"keys"_s, QJsonArray{QJsonObject{{u"id"_s, u"y"_s}, {u"title"_s, u"new"_s}}}}})}},
                 {u"y"_s, QJsonArray{send(u"closeDeckAppPopout"_s, {})}},
                 {u"a"_s, QJsonArray{send(u"openDeckAppPopout"_s, {{u"key"_s, u"gone"_s}, {u"options"_s, options}})}}});
        QTRY_COMPARE(deck()->viewKeyName(1), u"a"_s);
        const QImage beside = device()->keyImage(4);
        const auto open = [this] {
            device()->press(1);
            QTRY_COMPARE(deck()->viewKeyName(2), u"x"_s); // while it is held
            device()->release(1);
        };
        open();
        QCOMPARE(last(u"deckAppKeyLongPress"_s)["payload"_L1].toObject(), (QJsonObject{{u"key"_s, u"a"_s}}));
        QVERIFY(device()->keyImage(4) != beside); // dark
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(3), u"new"_s);
        QCOMPARE(events().count(u"deckAppKeyTap"_s), 1); // the long press was none
        tap(3);
        QTRY_COMPARE(deck()->viewKeyName(2), u"b"_s);
        QCOMPARE(device()->keyImage(4), beside);
        QTRY_COMPARE(last(u"deckAppPopoutDidClose"_s)["payload"_L1].toObject(), (QJsonObject{{u"key"_s, u"a"_s}}));

        // Going back only closes the popout, and so does any other key.
        open();
        tap(0);
        QVERIFY(deck()->hasView());
        QCOMPARE(deck()->viewKeyName(2), u"b"_s);
        open();
        tap(4);
        QCOMPARE(deck()->viewKeyName(2), u"b"_s);
        QTRY_COMPARE(events().count(u"deckAppPopoutDidClose"_s), 3);
        QCOMPARE(events().count(u"deckAppKeyTap"_s), 2);
        QVERIFY(!events().contains(u"deckAppDidGoBack"_s));

        tap(1); // short
        QTRY_COMPARE(events().count(u"deckAppKeyTap"_s), 3);
        QTRY_VERIFY([this] {
            QFile log(plugin()->log().path());
            return log.open(QIODevice::ReadOnly) && log.readAll().contains("Ignored openDeckAppPopout: There is no key with the ID “gone”.");
        }());
        QCOMPARE(deck()->viewKeyName(2), u"b"_s);
        tap(0);
        QVERIFY(!deck()->hasView());
    }

    void deckAppDoesNotKeepAnybody()
    {
        const QJsonObject refresh = fill(u"list"_s, some(u"b"_s, 3), true);
        openApp({{u"open"_s, QJsonArray{fill(u"list"_s, some(u"a"_s, 3), true)}}, {u"back"_s, QJsonArray{refresh}}, {u"b0"_s, QJsonArray{QJsonObject{{u"event"_s, u"closeDeckApp"_s}, {u"context"_s, u"$context"_s}}, refresh}}});
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"b0"_s);
        QVERIFY(deck()->hasView());
        tap(0); // the plugin only showed the same page again
        QVERIFY(!deck()->hasView());

        // What comes after the app was closed does not open it again.
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"b0"_s);
        tap(1);
        QTRY_VERIFY(!deck()->hasView());
        QTRY_COMPARE(events().count(u"deckAppDidClose"_s), 2);
        QTest::qWait(60);
        QVERIFY(!deck()->hasView());

        // Neither does a normal key, or one that nobody pressed.
        QVERIFY(deck()->assign(1, u"dev.kachel.deckapp.key"_s));
        QJsonObject other = refresh;
        other[u"context"_s] = deck()->instance(0)->context;
        command(1, {refresh, other});
        QVERIFY(!deck()->hasView());

        // The key is deleted while its app is open.
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        deck()->clear(0);
        QVERIFY(!deck()->hasView());
        QTRY_COMPARE(events().count(u"deckAppDidClose"_s), 3);
        QCOMPARE(last(u"deckAppDidClose"_s)["action"_L1], App);

        // The deck is unplugged.
        QVERIFY(deck()->assign(0, App));
        deck()->setSettings(0, {{u"open"_s, QJsonArray{refresh}}});
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"b0"_s);
        Q_EMIT device()->disconnected();
        QTRY_COMPARE(events().count(u"deckAppDidClose"_s), 4);
        QTRY_VERIFY(!deck());
    }

    void deckAppIgnoresNonsense()
    {
        const QJsonArray twins{QJsonObject{{u"id"_s, u"x"_s}}, QJsonObject{{u"id"_s, u"x"_s}}};
        openApp({{u"open"_s, QJsonArray{fill(u"list"_s, some(u"a"_s, 3)), fill(u"twins"_s, twins)}}});
        QTRY_COMPARE(deck()->viewKeyName(1), u"a0"_s);
        QTest::qWait(60);
        QCOMPARE(deck()->viewKeyName(1), u"a0"_s);
        QFile log(plugin()->log().path());
        QVERIFY(log.open(QIODevice::ReadOnly) && log.readAll().contains("Ignored setDeckApp: Two keys have the ID “x”."));
    }

    void deckAppOfACrashedPlugin()
    {
        openApp({{u"open"_s, QJsonArray{fill(u"list"_s, QJsonArray{QJsonObject{{u"id"_s, u"exit"_s}, {u"name"_s, u"exit"_s}}})}}});
        QTRY_COMPARE(deck()->viewKeyName(1), u"exit"_s);
        tap(1);
        QTRY_VERIFY(!deck()->hasView());
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running); // again
        QTRY_COMPARE(events().count(u"willAppear"_s), 2);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"exit"_s);
        host->remove(u"dev.kachel.deckapp"_s);
        QVERIFY(!deck()->hasView());
    }

    void deckAppThatCannotOpen()
    {
        setUp(u"dev.kachel.deckapp"_s);
        decks->addVirtualDeck(u"mk2"_s);
        QVERIFY(deck()->assign(0, App));
        const QImage before = device()->keyImage(0);
        tap(0); // the plugin was not started
        QVERIFY(!deck()->hasView());
        QVERIFY(device()->keyImage(0) != before); // a warning

        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        Q_EMIT device()->disconnected();
        QTRY_VERIFY(!deck());
        decks->addVirtualDeck(u"neo"_s);
        QVERIFY(!deck()->assign(0, App)); // too small, but it may come with a profile
        QSignalSpy feedback(plugin(), &ActionBackend::feedbackRequested);
        ActionEvent event;
        event.context = u"some key"_s;
        event.action = App;
        event.deck = deck();
        plugin()->keyDown(event);
        plugin()->keyUp(event);
        QCOMPARE(feedback.count(), 1);
        QCOMPARE(feedback.first().at(1), QVariant(false));
        QTest::qWait(60);
        QVERIFY(!events().contains(u"deckAppDidOpen"_s) && !events().contains(u"keyDown"_s) && !events().contains(u"keyUp"_s));
    }

    void exampleDeckApp()
    {
        copyFolder(QStringLiteral(EXAMPLES "/dev.kachel.scores.sdPlugin"), dir->filePath(u"plugins/dev.kachel.scores.sdPlugin"_s));
        createHost();
        decks->addVirtualDeck(u"mk2"_s);
        QVERIFY(deck()->assign(0, u"dev.kachel.scores.board"_s));
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        QTest::qWait(60);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Red, 0 points"_s);
        QCOMPARE(deck()->viewKeyName(4), u"Yellow, 0 points"_s);
        const QString shots = qEnvironmentVariable("KACHEL_SHOTS");
        const auto shoot = [&](const QString &name) {
            if (!shots.isEmpty()) {
                QImage all(5 * 110, 3 * 110, QImage::Format_RGB32);
                all.fill(QColor(40, 40, 40));
                QPainter painter(&all);
                for (int key = 0; key < 15; ++key) {
                    painter.drawImage(QRect(key % 5 * 110 + 7, key / 5 * 110 + 7, 96, 96), device()->keyImage(key));
                }
                painter.end();
                all.save(shots + u'/' + name);
            }
        };
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(2), u"Add 1 point"_s);
        tap(3);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Green 5"_s);
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Green 6"_s);
        shoot(u"scores-player.png"_s);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(2), u"Green, 6 points"_s);
        shoot(u"scores.png"_s);
        QCOMPARE(deck()->instance(0)->settings["points"_L1].toObject()["Green"_L1].toInt(), 6);
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(6), u"Hold to reset"_s);
        tap(6); // too short
        device()->press(6);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Green 0"_s);
        device()->release(6);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(2), u"Green, 0 points"_s);
        tap(0);
        QVERIFY(!deck()->hasView());
    }

    /** What people copy from the tutorial has to work. */
    void tutorialDeckApp()
    {
        QFile page(QStringLiteral(DOCS "/deck-app-tutorial.md"));
        QVERIFY(page.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(page.readAll());
        const auto code = [&content](const QString &language) {
            QStringList blocks;
            for (qsizetype from = 0; (from = content.indexOf("\n```"_L1 + language + u'\n', from)) >= 0;) {
                from += language.size() + 5;
                blocks.append(content.mid(from, content.indexOf("\n```"_L1, from) + 1 - from));
            }
            return blocks;
        };
        const QStringList json = code(u"json"_s);
        QCOMPARE(json.size(), 2);
        const QString target = dir->filePath(u"plugins/com.example.lights.sdPlugin"_s);
        QVERIFY(QDir().mkpath(target));
        const auto write = [&target](const QString &name, const QString &text) {
            QFile file(target + u'/' + name);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(text.toUtf8());
        };
        write(u"manifest.json"_s, json[0]);
        write(u"deck-apps.json"_s, json[1]);
        write(u"key.svg"_s, code(u"xml"_s).value(0));
        write(u"plugin.js"_s, code(u"js"_s).join(u'\n'));
        createHost();
        decks->addVirtualDeck(u"mk2"_s);
        QVERIFY(deck()->assign(0, u"com.example.lights.rooms"_s));
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        QTest::qWait(60);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Kitchen on"_s);
        tap(2);
        QTRY_COMPARE(deck()->viewKeyName(1), u"Office"_s);
        tap(3);
        QTRY_COMPARE(deck()->viewKeyName(3), u"Turn off"_s);
        tap(0);
        QTRY_COMPARE(deck()->viewKeyName(2), u"Office on"_s);
    }

    void insideMultiAction()
    {
        setUp();
        registry->add(std::make_unique<MultiActions>());
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, CoreActions::Multi));
        const QString step = deck()->addStep(deck()->instance(0)->context, 0, Two);
        deck()->setStepState(step, 1);
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        QCOMPARE(last(u"willAppear"_s)["context"_L1], step);
        tap(0);
        QTRY_VERIFY(events().contains(u"keyUp"_s));
        for (const QString &name : {u"willAppear"_s, u"keyDown"_s, u"keyUp"_s}) {
            const QJsonObject payload = last(name)["payload"_L1].toObject();
            QCOMPARE(payload["isInMultiAction"_L1].toBool(), true);
            QCOMPARE(payload["state"_L1].toInt(), 1);
            QVERIFY(!payload.contains("coordinates"_L1));
            QCOMPARE(payload["userDesiredState"_L1].toInt(-1), name == "willAppear"_L1 ? -1 : 1);
        }
        QTest::qWait(50);
        QCOMPARE(deck()->instance(0)->steps[0].state, 1);
    }

    void dials()
    {
        const QString Dial = u"dev.kachel.scripted.dial"_s;
        setUp();
        tearDown();
        QFile manifest(dir->filePath(u"plugins/dev.kachel.scripted.sdPlugin/manifest.json"_s));
        QVERIFY(manifest.open(QIODevice::ReadWrite));
        QJsonObject content = QJsonDocument::fromJson(manifest.readAll()).object();
        QJsonArray actions = content["Actions"_L1].toArray();
        actions.append(QJsonObject{{u"UUID"_s, Dial}, {u"Name"_s, u"Dial"_s}, {u"Icon"_s, u"imgs/key"_s}, {u"Controllers"_s, QJsonArray{u"Encoder"_s}}, {u"States"_s, QJsonArray{QJsonObject{{u"Image"_s, u"imgs/key"_s}}}},
                                   {u"Encoder"_s, QJsonObject{{u"layout"_s, u"$B1"_s}, {u"TriggerDescription"_s, QJsonObject{{u"Rotate"_s, u"Change it"_s}}}}}});
        content["Actions"_L1] = actions;
        manifest.resize(0);
        manifest.write(QJsonDocument(content).toJson());
        manifest.close();
        createHost();
        decks->addVirtualDeck(u"plus"_s);
        QVERIFY(!deck()->assign(0, Dial));
        QVERIFY(deck()->assign(DeckSlot::FirstDial + 2, Dial));
        QVERIFY(deck()->assign(0, One));
        QCOMPARE(deck()->dialHints(DeckSlot::FirstDial + 2).first(), u"Change it"_s);
        host->start();
        QTRY_COMPARE(events().count(u"willAppear"_s), 2);
        const QJsonObject info = received().first()["info"_L1].toObject()["devices"_L1].toArray().first().toObject();
        QCOMPARE(info["type"_L1].toInt(), 7);

        device()->turn(DeckSlot::FirstDial + 2, -2);
        QTRY_VERIFY(events().contains(u"dialRotate"_s));
        const QJsonObject turned = last(u"dialRotate"_s)["payload"_L1].toObject();
        QCOMPARE(turned["ticks"_L1].toInt(), -2);
        QCOMPARE(turned["pressed"_L1], QJsonValue(false));
        QCOMPARE(turned["controller"_L1], u"Encoder"_s);
        QCOMPARE(turned["coordinates"_L1].toObject(), (QJsonObject{{u"column"_s, 2}, {u"row"_s, 0}}));
        device()->press(DeckSlot::FirstDial + 2);
        device()->release(DeckSlot::FirstDial + 2);
        Q_EMIT device()->stripTouched(DeckSlot::FirstDial + 2, true, QPoint(5, 6));
        QTRY_VERIFY(events().contains(u"touchTap"_s));
        QVERIFY(events().contains(u"dialDown"_s) && events().contains(u"dialUp"_s) && !events().contains(u"keyDown"_s));
        const QJsonObject touched = last(u"touchTap"_s)["payload"_L1].toObject();
        QCOMPARE(touched["hold"_L1], QJsonValue(true));
        QCOMPARE(touched["tapPos"_L1].toArray(), (QJsonArray{5, 6}));

        const QString context = deck()->instance(DeckSlot::FirstDial + 2)->context;
        const QImage before = device()->keyImage(DeckSlot::FirstDial + 2);
        command(0, {QJsonObject{{u"event"_s, u"setFeedback"_s}, {u"context"_s, context}, {u"payload"_s, QJsonObject{{u"title"_s, u"Zoom"_s}, {u"indicator"_s, 70}}}},
                    QJsonObject{{u"event"_s, u"setTriggerDescription"_s}, {u"context"_s, context}, {u"payload"_s, QJsonObject{{u"rotate"_s, u"Zoom"_s}, {u"push"_s, u"Reset"_s}}}}});
        const QImage bar = device()->keyImage(DeckSlot::FirstDial + 2);
        QVERIFY(bar != before);
        QCOMPARE(deck()->dialHints(DeckSlot::FirstDial + 2).first(2), (QStringList{u"Zoom"_s, u"Reset"_s}));
        command(0, {QJsonObject{{u"event"_s, u"setFeedbackLayout"_s}, {u"context"_s, context}, {u"payload"_s, QJsonObject{{u"layout"_s, u"$A1"_s}}}}});
        QVERIFY(device()->keyImage(DeckSlot::FirstDial + 2) != bar);
    }

    void appsStartAndQuit()
    {
        setUp();
        tearDown();
        // A name of its own, or the plugins of other tests hear about it, too.
        const QString name = u"kachel-%1"_s.arg(QCoreApplication::applicationPid());
        QFile manifest(folder + "/manifest.json"_L1);
        QVERIFY(manifest.open(QIODevice::ReadWrite));
        const QByteArray content = manifest.readAll().replace("kachel-test-app", name.toUtf8());
        manifest.resize(0);
        manifest.write(content);
        manifest.close();
        createHost();
#ifdef Q_OS_WIN
        const QString program = dir->filePath(name + ".exe"_L1);
        const QString waiting = u"cmd"_s;
        const QStringList arguments{u"/d"_s, u"/c"_s, u"set /p line="_s};
#else
        const QString program = dir->filePath(name);
#ifdef Q_OS_MACOS
        const QString waiting = u"cat"_s; // sh starts another shell in its place
        const QStringList arguments;
#else
        const QString waiting = u"sh"_s;
        const QStringList arguments{u"-c"_s, u"read line"_s};
#endif
#endif
        QVERIFY(QFile::copy(QStandardPaths::findExecutable(waiting), program));
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        QTest::qWait(100);
        QVERIFY(!events().contains(u"applicationDidLaunch"_s));
        QProcess app;
        app.start(program, arguments); // waits
        QVERIFY(app.waitForStarted());
        QTRY_VERIFY(events().contains(u"applicationDidLaunch"_s));
        QCOMPARE(last(u"applicationDidLaunch"_s)["payload"_L1].toObject(), (QJsonObject{{u"application"_s, name + ".exe"_L1}}));
        // Also hears about those that were running first.
        host->restart(*plugin());
        QTRY_COMPARE(events().count(u"applicationDidLaunch"_s), 2);
        app.kill();
        app.waitForFinished();
        QTRY_VERIFY(events().contains(u"applicationDidTerminate"_s));
    }

    void deckComesAndGoes()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        Q_EMIT device()->disconnected();
        QTRY_VERIFY(!deck());
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        QTest::qWait(50);
        QCOMPARE(events(), QStringList{u"started"_s});

        decks->addVirtualDeck();
        QTRY_VERIFY(events().contains(u"titleParametersDidChange"_s));
        QCOMPARE(events().sliced(1), (QStringList{u"deviceDidConnect"_s, u"willAppear"_s, u"titleParametersDidChange"_s}));
        Q_EMIT device()->disconnected();
        QTRY_VERIFY(events().contains(u"deviceDidDisconnect"_s));
        QCOMPARE(events().sliced(4), (QStringList{u"willDisappear"_s, u"deviceDidDisconnect"_s}));
    }

    void settings()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        const QJsonArray send{
            QJsonObject{{u"event"_s, u"setSettings"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"by"_s, u"plugin"_s}}}},
            QJsonObject{{u"event"_s, u"getSettings"_s}, {u"context"_s, u"$context"_s}, {u"id"_s, u"request-1"_s}},
            QJsonObject{{u"event"_s, u"setResources"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"file"_s, u"/x"_s}}}},
        };
        command(0, send);
        QCOMPARE(deck()->instance(0)->settings, (QJsonObject{{u"by"_s, u"plugin"_s}}));
        QCOMPARE(deck()->instance(0)->resources, (QJsonObject{{u"file"_s, u"/x"_s}}));
        // One for the edit in command(), one as the reply. The plugin's own change is not echoed.
        QCOMPARE(events().count(u"didReceiveSettings"_s), 2);
        const QJsonObject reply = last(u"didReceiveSettings"_s);
        QCOMPARE(reply["id"_L1], u"request-1"_s);
        QCOMPARE(reply["payload"_L1].toObject()["settings"_L1].toObject(), (QJsonObject{{u"by"_s, u"plugin"_s}}));

        KeyAppearance look = deck()->instance(0)->appearance.first();
        look.title = u"Mine"_s;
        deck()->setAppearance(0, 0, look);
        QTRY_COMPARE(last(u"titleParametersDidChange"_s)["payload"_L1].toObject()["title"_L1].toString(), u"Mine"_s);
    }

    void globalSettings()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        command(0, {QJsonObject{{u"event"_s, u"setGlobalSettings"_s}, {u"context"_s, u"$plugin"_s}, {u"payload"_s, QJsonObject{{u"token"_s, u"secret"_s}}}}});
        const QFileInfo file(dir->filePath(u"settings/dev.kachel.scripted.json"_s));
        QVERIFY(file.exists());
#ifndef Q_OS_WIN // where the folder of the user keeps others out
        QCOMPARE(file.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
#endif

        tearDown(); // and again, as after a restart
        createHost();
        decks->addVirtualDeck();
        host->start();
        QTRY_COMPARE(events().count(u"willAppear"_s), 2);
        command(0, {QJsonObject{{u"event"_s, u"getGlobalSettings"_s}, {u"context"_s, u"$plugin"_s}, {u"id"_s, u"g"_s}}});
        const QJsonObject reply = last(u"didReceiveGlobalSettings"_s);
        QCOMPARE(reply["payload"_L1].toObject()["settings"_L1].toObject()["token"_L1], u"secret"_s);
        QCOMPARE(reply["id"_L1], u"g"_s);

        host->remove(u"dev.kachel.scripted"_s);
        QVERIFY(!QFileInfo::exists(file.filePath()));
        QVERIFY(!QFileInfo::exists(dir->filePath(u"plugins/dev.kachel.scripted.sdPlugin"_s)));
        QVERIFY(deck()->instance(0)); // the key stays for when the plugin comes back
    }

    void onlyOwnKeys()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        // A key of another plugin, which is not installed.
        ActionInstance foreign = *deck()->instance(0);
        foreign.action = u"com.example.other"_s;
        foreign.settings = {{u"password"_s, u"x"_s}};
        QVERIFY(deck()->paste(1, foreign));
        const QString context = deck()->instance(1)->context;
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        QSignalSpy urls(host.get(), &PluginHost::openUrlRequested);
        const QImage before = device()->keyImage(1);
        command(0,
                {
                    QJsonObject{{u"event"_s, u"getSettings"_s}, {u"context"_s, context}, {u"id"_s, u"steal"_s}},
                    QJsonObject{{u"event"_s, u"setSettings"_s}, {u"context"_s, context}, {u"payload"_s, QJsonObject()}},
                    QJsonObject{{u"event"_s, u"setTitle"_s}, {u"context"_s, context}, {u"payload"_s, QJsonObject{{u"title"_s, u"HA"_s}}}},
                    QJsonObject{{u"event"_s, u"openUrl"_s}, {u"payload"_s, QJsonObject{{u"url"_s, u"file:///usr/bin/true"_s}}}},
                    QJsonObject{{u"event"_s, u"openUrl"_s}, {u"payload"_s, QJsonObject{{u"url"_s, u"https://example.com/"_s}}}},
                });
        QCOMPARE(last(u"didReceiveSettings"_s)["id"_L1].toString(), QString()); // only the one from the edit in command()
        QCOMPARE(deck()->instance(1)->settings, foreign.settings);
        QCOMPARE(device()->keyImage(1), before);
        QCOMPARE(urls.size(), 1);
        QCOMPARE(urls[0][0].toUrl(), QUrl(u"https://example.com/"_s));
    }

    void statesAndImages()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(4, Two));
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        QCOMPARE(last(u"willAppear"_s)["payload"_L1].toObject()["state"_L1], 0);
        tap(4);
        QCOMPARE(deck()->instance(4)->state, 1); // two states take turns by themselves
        QTRY_COMPARE(events().count(u"keyUp"_s), 1);
        const QString red = u"data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 1 1'><rect width='1' height='1' fill='red'/></svg>"_s;
        command(4,
                {
                    QJsonObject{{u"event"_s, u"setImage"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"image"_s, red}}}},
                    QJsonObject{{u"event"_s, u"setTitle"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"title"_s, QString()}}}},
                    QJsonObject{{u"event"_s, u"setState"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"state"_s, 1}}}},
                });
        QCOMPARE(deck()->instance(4)->state, 1);
        QCOMPARE(device()->keyImage(4).pixelColor(48, 30), QColor(Qt::red));
        // Without an image, the one from the manifest returns.
        command(4, {QJsonObject{{u"event"_s, u"setImage"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject()}}});
        QCOMPARE(device()->keyImage(4).pixelColor(48, 30), QColor(Qt::blue));
    }

    void crashAndRestart()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        const int firstPid = received().first()["pid"_L1].toInt();
        QTRY_VERIFY(!device()->keyImage(0).isNull());
        for (int run = 2; run <= 3; ++run) {
            deck()->setSettings(0, {{u"exit"_s, 1}});
            tap(0);
            QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Waiting);
            tap(0); // nobody there: must not reach the next run
            QTRY_COMPARE(events().count(u"willAppear"_s), run);
        }
        QCOMPARE(events().count(u"keyDown"_s), 2);
        QVERIFY(last(u"started"_s)["pid"_L1].toInt() != firstPid);

        tap(0);
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Failed); // no delays left
        QVERIFY(!plugin()->problem().isEmpty());
        plugin()->restart();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
    }

    void endsWithTheApp()
    {
#ifdef Q_OS_WIN
        QSKIP("Looks for the process like Unix does");
#else
        setUp();
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        const pid_t pid = received().first()["pid"_L1].toInt();
        QCOMPARE(::kill(pid, 0), 0);
        tearDown();
#ifdef Q_OS_MACOS
        // Craft puts a starter in front of Node.js. Then the plugin only ends once its connection is gone.
        QTRY_COMPARE(::kill(pid, 0), -1);
#else
        QCOMPARE(::kill(pid, 0), -1);
#endif
#endif
    }

    void settingsPage()
    {
        setUp();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, One));
        host->start();
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        const QString context = deck()->instance(0)->context;
        QVERIFY(!host->openPage(u"unknown"_s));
        const auto page = host->openPage(context);
        QVERIFY(page);
        QVERIFY(QFileInfo::exists(page->url.toLocalFile()));
        const QJsonArray arguments = QJsonDocument::fromJson(page->script.section(u"..."_s, 1).chopped(1).toUtf8()).array();
        QCOMPARE(arguments.size(), 5);

        QWebSocket socket;
        QSignalSpy texts(&socket, &QWebSocket::textMessageReceived);
        const auto send = [&socket](const QJsonObject &message) {
            socket.sendTextMessage(QString::fromUtf8(QJsonDocument(message).toJson()));
        };
        connect(&socket, &QWebSocket::connected, this, [&] {
            send({{u"event"_s, arguments[2]}, {u"uuid"_s, arguments[1]}});
        });
        socket.open(QUrl(u"ws://127.0.0.1:"_s + arguments[0].toString()));
        QTRY_VERIFY(events().contains(u"propertyInspectorDidAppear"_s));

        // From the page to the plugin, without an echo.
        send({{u"event"_s, u"setSettings"_s}, {u"context"_s, u"whatever"_s}, {u"payload"_s, QJsonObject{{u"by"_s, u"page"_s}}}});
        QTRY_VERIFY(events().contains(u"didReceiveSettings"_s));
        QCOMPARE(deck()->instance(0)->settings, (QJsonObject{{u"by"_s, u"page"_s}}));
        QCOMPARE(texts.size(), 0);
        send({{u"event"_s, u"sendToPlugin"_s}, {u"payload"_s, u"ping"_s}});
        QTRY_COMPARE(texts.size(), 1);
        QVERIFY(texts[0][0].toString().contains("sendToPropertyInspector"_L1));
        QVERIFY(texts[0][0].toString().contains("ping"_L1));

        // From the plugin to the page.
        command(0, {QJsonObject{{u"event"_s, u"setSettings"_s}, {u"context"_s, u"$context"_s}, {u"payload"_s, QJsonObject{{u"by"_s, u"plugin"_s}}}}});
        QTRY_COMPARE(texts.size(), 2);
        QVERIFY(texts[1][0].toString().contains("didReceiveSettings"_L1));

        QSignalSpy closed(&socket, &QWebSocket::disconnected);
        host->closePage(context);
        QVERIFY(closed.wait());
        QTRY_VERIFY(events().contains(u"propertyInspectorDidDisappear"_s));
    }

    void bundledProfile()
    {
        setUp();
        host->start();
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, u"dev.kachel.scripted.one"_s));
        QTRY_VERIFY(events().contains(u"willAppear"_s));
        const QString home = deck()->profile().id;
        const auto request = [this](const QJsonObject &payload) {
            return QJsonObject{{u"event"_s, u"switchToProfile"_s}, {u"context"_s, u"$plugin"_s}, {u"device"_s, deck()->device()->id()}, {u"payload"_s, payload}};
        };
        command(0, {request({{u"profile"_s, u"profiles/bundled"_s}})});
        QCOMPARE(deck()->profile().name, u"Bundled"_s);
        QCOMPARE(deck()->profiles().size(), 2);
        QCOMPARE(deck()->instance(0)->settings["bundled"_L1].toBool(), true);

        command(0, {request({})}); // back to where it came from
        QCOMPARE(deck()->profile().id, home);
        command(0, {request({{u"profile"_s, u"profiles/bundled"_s}, {u"page"_s, 1}})});
        QCOMPARE(deck()->profiles().size(), 2);
        QVERIFY(deck()->instance(9));
        deck()->switchProfile(home);
        command(0, {request({{u"profile"_s, u"profiles/mini"_s}})}); // for another kind of deck
        QCOMPARE(deck()->profile().id, home);
    }

    void deepLink()
    {
        setUp();
        host->start();
        QTRY_COMPARE(plugin()->status(), PluginBackend::Status::Running);
        QVERIFY(!host->openDeepLink(QUrl(u"streamdeck://plugins/message/com.example.other/x"_s)));
        QVERIFY(host->openDeepLink(QUrl(u"streamdeck://plugins/message/dev.kachel.scripted/auth?code=1"_s)));
        QTRY_COMPARE(last(u"didReceiveDeepLink"_s)["payload"_L1].toObject()["url"_L1].toString(), u"auth?code=1"_s);
    }

    void htmlPlugin()
    {
        setUp(u"dev.kachel.web"_s);
        decks->addVirtualDeck();
        QVERIFY(deck()->assign(0, u"dev.kachel.web.count"_s));
        QSignalSpy titles(plugin(), &PluginBackend::titleRequested);
        host->start();
        QTRY_COMPARE_WITH_TIMEOUT(titles.size(), 1, 20000);
        QCOMPARE(titles[0][1].toString(), u"ready"_s);
        tap(0);
        QTRY_COMPARE(titles.size(), 2);
        const QString title = titles[1][1].toString();
        QVERIFY2(title.section(u' ', 1).toInt() >= 5, qPrintable(title)); // slowed down timers only tick once a second
        QFile log(plugin()->log().path());
        QVERIFY(log.open(QIODevice::ReadOnly) && log.readAll().contains("web plugin sees a key"));
    }
};

QTEST_MAIN(TestPluginHost)

#include "tst_pluginhost.moc"
