// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions/deckactions.h"
#include "actions/multiactions.h"
#include "core/coreactions.h"
#include "core/deckcontroller.h"
#include "device/fakedevice.h"
#include "movinggif.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class RecordingBackend : public ActionBackend
{
    Q_OBJECT
public:
    QStringList log;
    std::function<bool()> back; ///< for viewBack()

    QString id() const override
    {
        return u"test"_s;
    }
    QString category() const override
    {
        return u"Test"_s;
    }
    QList<ActionDefinition> actions() const override
    {
        ActionDefinition plain{.uuid = u"t.plain"_s, .name = u"Plain"_s, .icon = {}, .tooltip = {}, .propertyInspector = {}, .states = {StateDefinition()}};
        ActionDefinition toggle = plain;
        toggle.uuid = u"t.toggle"_s;
        toggle.states = {StateDefinition{.title = u"off"_s}, StateDefinition{.title = u"on"_s}};
        ActionDefinition dial = plain;
        dial.uuid = u"t.dial"_s;
        dial.supportsKeys = false;
        dial.supportsDials = true;
        dial.dialLayout = u"$B1"_s;
        dial.dialHints = {u"Turn it"_s};
        return {plain, toggle, dial};
    }
    void appear(const ActionEvent &e) override
    {
        log << u"appear %1,%2"_s.arg(e.column).arg(e.row);
    }
    void disappear(const ActionEvent &e) override
    {
        log << u"disappear %1,%2"_s.arg(e.column).arg(e.row);
    }
    void keyDown(const ActionEvent &e) override
    {
        log << u"down %1"_s.arg(e.state);
    }
    void keyUp(const ActionEvent &e) override
    {
        log << u"up %1"_s.arg(e.state);
    }
    void dialTurned(const ActionEvent &e, int ticks, bool pressed) override
    {
        log << u"turn %1 %2 %3"_s.arg(e.column).arg(ticks).arg(pressed);
    }
    void dialTouched(const ActionEvent &e, bool hold, QPoint position) override
    {
        log << u"touch %1 %2 %3,%4"_s.arg(e.column).arg(hold).arg(position.x()).arg(position.y());
    }
    void viewKeyDown(const QString &, const QString &key) override
    {
        log << "view "_L1 + key;
    }
    void viewKeyUp(const QString &) override
    {
        log << u"view up"_s;
    }
    bool viewBack(const QString &) override
    {
        return back && back();
    }
    void settingsEdited(const ActionEvent &e) override
    {
        log << u"settings %1"_s.arg(e.settings["a"_L1].toInt());
    }
};

class TestDeckController : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<ProfileStore> store;
    std::unique_ptr<ActionRegistry> registry;
    RecordingBackend *backend = nullptr;
    std::unique_ptr<DeckController> deck;
    FakeDevice *device = nullptr;

    void open(const QString &model = u"xl"_s)
    {
        deck.reset();
        auto fake = std::make_unique<FakeDevice>(model);
        device = fake.get();
        deck = std::make_unique<DeckController>(std::move(fake), store.get(), registry.get());
    }
    void tap(int key)
    {
        device->press(key);
        device->release(key);
    }

private Q_SLOTS:
    void init()
    {
        dir = std::make_unique<QTemporaryDir>();
        store = std::make_unique<ProfileStore>(dir->path());
        registry = std::make_unique<ActionRegistry>();
        registry->add(std::make_unique<DeckActions>());
        registry->add(std::make_unique<MultiActions>());
        backend = static_cast<RecordingBackend *>(registry->add(std::make_unique<RecordingBackend>()));
        open();
    }

    void cleanup()
    {
        deck.reset();
        registry.reset();
    }

    void startsWithOneEmptyProfile()
    {
        QCOMPARE(deck->profiles().size(), 1);
        QCOMPARE(deck->profile().pageOrder().size(), 1);
        QCOMPARE(device->keyImage(31).size(), QSize(96, 96));
        tap(0); // nothing assigned, must not crash
    }

    void pressAndRelease()
    {
        QVERIFY(deck->assign(9, u"t.plain"_s));
        tap(9);
        QCOMPARE(backend->log, (QStringList{u"appear 1,1"_s, u"down 0"_s, u"up 0"_s}));
        QVERIFY(!deck->assign(9, u"unknown"_s));
        QVERIFY(!deck->assign(32, u"t.plain"_s));
    }

    void dials()
    {
        constexpr int Second = DeckSlot::FirstDial + 1;
        QVERIFY(!deck->assign(Second, u"t.dial"_s)); // none on this deck
        open(u"plus"_s);
        backend->log.clear();
        const QImage empty = device->keyImage(Second);
        QCOMPARE(empty.size(), DeckSlot::DialSize);
        QVERIFY(!deck->assign(0, u"t.dial"_s));
        QVERIFY(!deck->assign(Second, u"t.plain"_s));
        QVERIFY(!deck->assign(DeckSlot::FirstDial + 4, u"t.dial"_s));
        QVERIFY(deck->assign(Second, u"t.dial"_s));
        QCOMPARE(deck->dialHints(Second), QStringList{u"Turn it"_s});

        device->turn(Second, -3);
        device->press(Second);
        device->turn(Second, 1);
        device->release(Second);
        Q_EMIT device->stripTouched(Second, true, QPoint(20, 30));
        device->turn(DeckSlot::FirstDial, 1); // nothing there
        QCOMPARE(backend->log, (QStringList{u"appear 1,0"_s, u"turn 1 -3 0"_s, u"down 0"_s, u"turn 1 1 1"_s, u"up 0"_s, u"touch 1 1 20,30"_s}));

        const QString context = deck->instance(Second)->context;
        const auto show = [&](const QJsonObject &values) {
            Q_EMIT backend->stripRequested(context, values);
            return device->keyImage(Second);
        };
        const QImage low = show({{u"title"_s, u"Level"_s}, {u"indicator"_s, 0}});
        const QImage high = show({{u"indicator"_s, 100}});
        QVERIFY(low != empty && high != low);
        QCOMPARE(show({{u"indicator"_s, 0}}), low); // the title stayed
        Q_EMIT backend->dialHintsRequested(context, {u"Zoom"_s, {}, u"Reset"_s});
        QCOMPARE(deck->dialHints(Second).value(2), u"Reset"_s);

        // Pages keep their dials, also in the file.
        const QString first = deck->page().id;
        deck->addPage();
        QVERIFY(!deck->instance(Second));
        Q_EMIT device->swiped(-1);
        QCOMPARE(deck->page().id, first);
        open(u"plus"_s);
        QCOMPARE(deck->instance(Second)->context, context);
    }

    void dialActions()
    {
        open(u"plus"_s);
        QVERIFY(deck->assign(DeckSlot::FirstDial, CoreActions::Dial));
        const QString dial = deck->instance(DeckSlot::FirstDial)->context;
        QVERIFY(!deck->addStep(dial, 1, u"t.plain"_s).isEmpty());
        backend->log.clear();
        device->turn(DeckSlot::FirstDial, -1);
        QTest::qWait(20);
        QVERIFY(!backend->log.contains(u"down 0"_s));
        device->turn(DeckSlot::FirstDial, 1);
        QTRY_VERIFY(backend->log.contains(u"up 0"_s));
        QCOMPARE(backend->log.count(u"down 0"_s), 1);

        // The brightness has a dial of its own.
        QVERIFY(deck->assign(DeckSlot::FirstDial + 1, DeckActions::Brightness));
        deck->setBrightness(50);
        const QImage half = device->keyImage(DeckSlot::FirstDial + 1);
        device->turn(DeckSlot::FirstDial + 1, 5);
        QCOMPARE(deck->brightness(), 60);
        QVERIFY(device->keyImage(DeckSlot::FirstDial + 1) != half);
    }

    void otherDecks()
    {
        for (const QString &model : FakeDevice::models()) {
            open(model);
            QVERIFY(deck->assign(0, u"t.plain"_s));
            QVERIFY(!deck->assign(device->keyCount(), u"t.plain"_s));
            QCOMPARE(device->keyImage(0).size(), device->pictureSize(0));
            backend->log.clear();
            tap(0);
            QCOMPARE(backend->log, (QStringList{u"down 0"_s, u"up 0"_s}));
        }
        open(u"neo"_s);
        const QImage bar = device->keyImage(DeckSlot::InfoBar);
        QCOMPARE(bar.size(), QSize(248, 58));
        const QString first = deck->page().id;
        deck->addPage();
        QVERIFY(device->keyImage(DeckSlot::InfoBar) != bar); // tells the page
        Q_EMIT device->swiped(-1); // its touch points
        QCOMPARE(deck->page().id, first);
    }

    void scrollingViews()
    {
        open(u"mk2"_s);
        QVERIFY(deck->assign(0, u"t.plain"_s));
        const QString context = deck->instance(0)->context;
        const auto some = [](const QString &name, int count) {
            QList<ViewKey> keys;
            for (int i = 0; i < count; ++i) {
                keys.append(ViewKey{.id = name + QString::number(i), .name = name + QString::number(i)});
            }
            return keys;
        };
        const auto first = [this] {
            return deck->viewKeyName(1);
        };
        Q_EMIT backend->viewRequested(context, some(u"a"_s, 12)); // three rows of four
        QCOMPARE(deck->viewKeyName(0), u"Back"_s);
        QCOMPARE(deck->viewKeyName(14), u"a11"_s);
        QVERIFY(deck->viewKeyName(5).isEmpty() && deck->viewKeyName(10).isEmpty());
        const QImage empty = device->keyImage(10);
        Q_EMIT backend->viewRequested(context, some(u"a"_s, 15));
        QCOMPARE(deck->viewKeyName(5), u"Scroll Up"_s);
        QCOMPARE(deck->viewKeyName(10), u"Scroll Down"_s);
        const QImage down = device->keyImage(10);
        QVERIFY(down != empty);
        tap(5);
        QCOMPARE(first(), u"a0"_s);
        device->press(10);
        QCOMPARE(first(), u"a0"_s); // only when it is released
        device->release(10);
        QCOMPARE(first(), u"a12"_s);
        QVERIFY(device->keyImage(10) != down); // dim now
        QCOMPARE(device->keyImage(4), empty);
        tap(10);
        QCOMPARE(first(), u"a12"_s);
        Q_EMIT backend->viewRequested(context, some(u"a"_s, 15)); // an update does not scroll
        QCOMPARE(first(), u"a12"_s);

        // Something else begins at its top, and the way back leads to where the user was.
        Q_EMIT backend->viewRequested(context, some(u"b"_s, 30));
        QCOMPARE(first(), u"b0"_s);
        backend->back = [&] {
            Q_EMIT backend->viewRequested(context, some(u"a"_s, 15));
            return true;
        };
        tap(0);
        QCOMPARE(first(), u"a12"_s);
        QVERIFY(deck->hasView());

        // What was under the finger counts, even if something else is there in the end.
        backend->log.clear();
        device->press(1);
        Q_EMIT backend->viewRequested(context, some(u"c"_s, 3));
        QVERIFY(backend->log.isEmpty());
        device->release(1);
        QCOMPARE(backend->log, QStringList{u"view a12"_s});
        QList<ViewKey> held = some(u"d"_s, 1);
        held[0].actsOnPress = true;
        Q_EMIT backend->viewRequested(context, held);
        backend->log.clear();
        device->press(1);
        QCOMPARE(backend->log, QStringList{u"view d0"_s});
        device->release(1);
        QCOMPARE(backend->log, (QStringList{u"view d0"_s, u"view up"_s}));

        // One key at a time: any other one ends it, and what was only touched does nothing.
        QList<ViewKey> several = some(u"f"_s, 20);
        several[0].actsOnPress = several[1].actsOnPress = true;
        for (const int other : {2, 3, 10, 0}) { // held as well, a normal one, scroll, back
            backend->back = [] {
                return true;
            };
            Q_EMIT backend->viewRequested(context, several, u"several"_s);
            const QImage normal = device->keyImage(1);
            backend->log.clear();
            device->press(1);
            QVERIFY(device->keyImage(1) != normal || normal == empty);
            device->press(other);
            QCOMPARE(backend->log.count(u"view up"_s), 1);
            QCOMPARE(device->keyImage(1), normal);
            device->release(1);
            device->release(other);
            QCOMPARE(backend->log.count(u"view up"_s), other == 2 ? 2 : 1);
            QCOMPARE(backend->log.contains(u"view f2"_s), other == 3);
            Q_EMIT backend->viewRequested(context, some(u"g"_s, 1));
        }
        backend->back = nullptr;

        // The screen is locked while a finger is on a key.
        Q_EMIT backend->viewRequested(context, some(u"e"_s, 1));
        deck->setScreensaver({.minutes = 0, .whenLocked = true, .picture = {}});
        backend->log.clear();
        for (const int key : {1, 0}) {
            device->press(key);
            deck->setLocked(true);
            device->release(key);
            deck->setLocked(false);
            QVERIFY(backend->log.isEmpty() && deck->hasView());
        }
        Q_EMIT backend->viewRequested(context, held);
        device->press(1);
        deck->setLocked(true);
        device->release(1);
        QCOMPARE(backend->log.last(), u"view up"_s); // or it would go on forever
        deck->setLocked(false);

        deck->setNavigationRight(true);
        QCOMPARE(deck->viewKeyName(4), u"Back"_s);
        QCOMPARE(deck->viewKeyName(0), u"d0"_s);
        backend->back = nullptr;
        device->press(4);
        QVERIFY(deck->hasView());
        device->release(4);
        QVERIFY(!deck->hasView());
    }

    void pictureBehindTheKeys()
    {
        QImage picture(80, 40, QImage::Format_RGB32);
        picture.fill(Qt::blue);
        for (int x = 0; x < 40; ++x) {
            for (int y = 0; y < 40; ++y) {
                picture.setPixelColor(x, y, Qt::red);
            }
        }
        const QString path = dir->filePath(u"wall.png"_s);
        QVERIFY(picture.save(path));
        deck->assign(0, u"t.plain"_s);
        const QImage plain = device->keyImage(0);
        deck->setBackground(deck->profile().id, path);
        QCOMPARE(device->keyImage(8).pixelColor(48, 48), QColor(Qt::red)); // without an action
        QCOMPARE(device->keyImage(0).pixelColor(2, 2), QColor(Qt::red));
        QCOMPARE(device->keyImage(31).pixelColor(48, 48), QColor(Qt::blue));
        deck->setProfileOptions(deck->profile().id, {.carousel = false});
        QCOMPARE(deck->profile().background, path);
        const QString other = deck->createProfile(u"Other"_s);
        deck->switchProfile(other);
        QCOMPARE(device->keyImage(31).pixelColor(48, 48), QColor(Qt::black));
        open();
        deck->switchProfile(deck->profiles().first().id);
        QCOMPARE(device->keyImage(31).pixelColor(48, 48), QColor(Qt::blue));
        deck->setBackground(deck->profile().id, {});
        QCOMPARE(device->keyImage(0), plain);
    }

    void pageAndSleepKeys()
    {
        QVERIFY(deck->assign(0, DeckActions::GoToPage));
        deck->setSettings(0, {{u"page"_s, 2}});
        const QString first = deck->page().id;
        tap(0); // there is none
        QCOMPARE(deck->page().id, first);
        deck->addPage();
        const QString second = deck->page().id;
        QVERIFY(deck->assign(1, DeckActions::Sleep));
        deck->goToPage(first);
        tap(0);
        QCOMPARE(deck->page().id, second);
        tap(1);
        QVERIFY(deck->isAsleep());
        tap(1); // only wakes it
        QVERIFY(!deck->isAsleep());
    }

    void twoStatesToggle()
    {
        deck->assign(0, u"t.toggle"_s);
        const QImage off = device->keyImage(0);
        tap(0);
        QCOMPARE(deck->instance(0)->state, 1);
        QVERIFY(device->keyImage(0) != off);
        tap(0);
        QCOMPARE(deck->instance(0)->state, 0);
        QCOMPARE(device->keyImage(0), off);
    }

    void steps()
    {
        deck->assign(0, CoreActions::MultiSwitch);
        const QString parent = deck->instance(0)->context;
        const QString plain = deck->addStep(parent, 0, u"t.plain"_s);
        const QString pause = deck->addStep(parent, 0, CoreActions::Delay);
        const QString toggle = deck->addStep(parent, 1, u"t.toggle"_s);
        QVERIFY(!plain.isEmpty() && !pause.isEmpty() && !toggle.isEmpty());
        QVERIFY(deck->addStep(parent, 0, CoreActions::Multi).isEmpty());
        deck->setSettings(plain, {{u"a"_s, 7}});
        deck->setSettings(pause, {{u"duration"_s, 200}});
        deck->setStepState(toggle, 1);
        deck->moveStep(pause, 0, 0);
        deck->saveNow();
        open(); // everything has to survive the way through both languages
        const ActionInstance *key = deck->instance(0);
        QCOMPARE(key->steps.size(), 3);
        QCOMPARE(key->steps[0].context, pause);
        QCOMPARE(key->steps[1].settings["a"_L1].toInt(), 7);
        QCOMPARE(key->steps[2].lane, 1);
        QCOMPARE(key->steps[2].state, 1);
        QVERIFY(deck->find(toggle)->inMulti);

        backend->log.clear();
        QElapsedTimer time;
        time.start();
        tap(0);
        QCOMPARE(deck->instance(0)->state, 1);
        QVERIFY(backend->log.isEmpty());
        QTRY_COMPARE(backend->log, (QStringList{u"down 0"_s, u"up 0"_s}));
        QVERIFY2(time.elapsed() >= 240, qPrintable(QString::number(time.elapsed())));
        QTest::qWait(100);
        tap(0);
        QTRY_COMPARE(backend->log.sliced(2), (QStringList{u"down 1"_s, u"up 1"_s}));
        // Ends in the middle without leaving a key pressed.
        tap(0);
        QTest::qWait(100);
        tap(0);
        deck.reset();
        QCOMPARE(backend->log.count(u"down 0"_s) + backend->log.count(u"down 1"_s), backend->log.count(u"up 0"_s) + backend->log.count(u"up 1"_s));
    }

    void animatedKeys()
    {
        const QString file = dir->filePath(u"moving.gif"_s);
        QFile moving(file);
        QVERIFY(moving.open(QIODevice::WriteOnly) && moving.write(QByteArray::fromBase64(MovingGif)) > 0);
        moving.close();
        deck->assign(0, u"t.plain"_s);
        deck->assign(1, u"t.plain"_s);
        const auto color = [&](int key) {
            return device->keyImage(key).pixelColor(48, 48);
        };
        QSignalSpy frames(deck.get(), &DeckController::frameShown);
        QSignalSpy updates(deck.get(), &DeckController::keyUpdated);
        KeyAppearance look;
        look.image = file;
        deck->setAppearance(0, 0, look);
        QCOMPARE(color(0), QColor(Qt::red));
        updates.clear();
        for (const Qt::GlobalColor next : {Qt::blue, Qt::yellow, Qt::red, Qt::blue}) {
            QTRY_COMPARE(color(0), QColor(next));
        }
        QCOMPARE(updates.size(), 0); // would make the editor read everything again
        QCOMPARE(frames.size(), 0);
        deck->setWatched(true);
        QTRY_VERIFY(frames.size() > 2);

        // The same from an action, and not while the key is out of sight.
        Q_EMIT backend->imageRequested(deck->instance(1)->context, u"data:image/gif;base64,"_s + QString::fromLatin1(MovingGif), -1);
        QTRY_COMPARE(color(1), QColor(Qt::yellow));
        deck->addPage();
        frames.clear();
        QTest::qWait(300);
        QCOMPARE(frames.size(), 0);
        QCOMPARE(color(0), QColor(Qt::black));
        deck->turnPage(-1);
        QTRY_VERIFY(frames.size() > 2);
        deck->setScreensaver({.minutes = 1});
        deck->previewScreensaver();
        QVERIFY(deck->isAsleep());
        frames.clear();
        QTest::qWait(300);
        QCOMPARE(frames.size(), 0);
        device->press(5); // wakes it
        QTRY_VERIFY(frames.size() > 2);
        deck->setAppearance(0, 0, {});
        Q_EMIT backend->imageRequested(deck->instance(1)->context, {}, -1);
        QTest::qWait(50);
        frames.clear();
        QTest::qWait(300);
        QCOMPARE(frames.size(), 0);
    }

    void undo()
    {
        QSignalSpy changed(deck.get(), &DeckController::historyChanged);
        QVERIFY(!deck->canUndo());
        deck->assign(0, u"t.plain"_s);
        QVERIFY(deck->canUndo() && changed.size() == 1);
        const QImage before = device->keyImage(0);
        deck->setAppearance(0, 0, {.title = u"Hello"_s, .image = {}, .style = {}});
        QVERIFY(device->keyImage(0) != before);
        deck->undo();
        QCOMPARE(device->keyImage(0), before);
        deck->undo();
        QVERIFY(!deck->instance(0) && !deck->canUndo() && deck->canRedo());
        deck->redo();
        deck->redo();
        QCOMPARE(deck->instance(0)->appearance[0].title, u"Hello"_s);
    }

    void moveSwapsAndTellsPositions()
    {
        deck->assign(0, u"t.plain"_s);
        deck->assign(1, u"t.toggle"_s);
        const QString first = deck->instance(0)->context;
        backend->log.clear();
        deck->move(0, 1);
        QCOMPARE(deck->instance(1)->context, first);
        QCOMPARE(deck->instance(0)->action, u"t.toggle"_s);
        QCOMPARE(backend->log, (QStringList{u"disappear 0,0"_s, u"disappear 1,0"_s, u"appear 0,0"_s, u"appear 1,0"_s}));
        deck->move(1, 20);
        QVERIFY(!deck->instance(1));
        QCOMPARE(deck->instance(20)->context, first);
    }

    void folder()
    {
        deck->assign(5, u"t.plain"_s);
        deck->assign(3, CoreActions::Folder);
        const QString root = deck->page().id;
        backend->log.clear();
        device->press(3);
        QVERIFY(!deck->page().isFolder());
        device->release(3);
        QVERIFY(deck->page().isFolder());
        QCOMPARE(backend->log, QStringList{u"disappear 5,0"_s});
        QCOMPARE(deck->instance(0)->action, QString(CoreActions::Back));
        deck->assign(7, u"t.plain"_s);
        QCOMPARE(deck->profile().pages.size(), 2);
        tap(0);
        QCOMPARE(deck->page().id, root);
        QCOMPARE(deck->folderSize(3), 1);

        tap(3);
        deck->assign(4, CoreActions::Folder); // nested
        tap(0);
        QCOMPARE(deck->profile().pages.size(), 3);
        deck->clear(3);
        QCOMPARE(deck->profile().pages.size(), 1);
        QCOMPARE(deck->page().id, root);
    }

    void releaseReachesTheActionThatWasPressed()
    {
        deck->assign(2, u"t.plain"_s);
        deck->addPage();
        const QString second = deck->page().id;
        deck->turnPage(1);
        QVERIFY(deck->page().id != second);
        backend->log.clear();
        device->press(2);
        deck->goToPage(second);
        deck->assign(2, u"t.toggle"_s);
        device->release(2);
        QCOMPARE(backend->log, (QStringList{u"disappear 2,0"_s, u"appear 2,0"_s}));
        QCOMPARE(deck->instance(2)->state, 0); // the new action must not toggle
    }

    void pages()
    {
        const QString first = deck->page().id;
        deck->addPage();
        deck->addPage();
        QCOMPARE(deck->profile().pageOrder().size(), 3);
        deck->turnPage(1);
        QCOMPARE(deck->page().id, first);
        deck->turnPage(-1);
        deck->removePage(deck->page().id);
        QCOMPARE(deck->profile().pageOrder().size(), 2);
        deck->goToPage(first);
        deck->assign(0, u"t.plain"_s);
        deck->removePage(first);
        deck->removePage(deck->page().id);
        QCOMPARE(deck->profile().pageOrder().size(), 1); // never without a page
        QVERIFY(deck->page().keys.isEmpty());
    }

    void carousel()
    {
        const QString id = deck->profile().id;
        const QString first = deck->page().id;
        QVERIFY(deck->profile().options.carousel); // also for profiles from before there was a choice
        deck->assign(0, DeckActions::PreviousPage);
        for (int i = 0; i < 9; ++i) {
            deck->addPage();
        }
        const QString last = deck->page().id;
        QCOMPARE(deck->profile().pageOrder().size(), 10);
        deck->assign(0, DeckActions::NextPage);
        tap(0);
        QCOMPARE(deck->page().id, first);
        tap(0);
        QCOMPARE(deck->page().id, last);

        deck->setProfileOptions(id, {.carousel = false});
        tap(0);
        QCOMPARE(deck->page().id, last);
        deck->turnPage(-1);
        QVERIFY(deck->page().id != last);
        deck->goToPage(first);
        tap(0);
        QCOMPARE(deck->page().id, first);
        deck->turnPage(1);
        QVERIFY(deck->page().id != first);

        open();
        QVERIFY(!deck->profile().options.carousel);
    }

    void returnsToLastPage()
    {
        const QString id = deck->profile().id;
        const QString first = deck->page().id;
        deck->addPage();
        const QString second = deck->page().id;
        const QString other = deck->createProfile(u"Other"_s);
        deck->switchProfile(id);
        QCOMPARE(deck->page().id, first);

        deck->setProfileOptions(id, {.resume = true});
        deck->goToPage(second);
        deck->switchProfile(other);
        deck->switchProfile(id);
        QCOMPARE(deck->page().id, second);
        // The remembered page may be gone.
        deck->goToPage(first);
        deck->switchProfile(other);
        const QString copy = deck->duplicateProfile(id, u"Copy"_s);
        deck->switchProfile(copy);
        QVERIFY(deck->profile().options.resume);
        QCOMPARE(deck->page().id, deck->profile().pageOrder().first());
        deck->switchProfile(id);
        deck->removePage(first);
        QCOMPARE(deck->page().id, second);
        open();
        QVERIFY(deck->profile().options.resume);
        QCOMPARE(deck->page().id, second);
    }

    void ownBrightness()
    {
        const QString id = deck->profile().id;
        deck->setBrightness(60);
        const QString dim = deck->createProfile(u"Dim"_s);
        QSignalSpy changed(deck.get(), &DeckController::brightnessChanged);
        deck->setProfileOptions(dim, {.brightness = 20});
        QCOMPARE(device->brightness(), 20);
        QCOMPARE(changed.size(), 1);
        deck->switchProfile(id);
        QCOMPARE(device->brightness(), 60);
        deck->switchProfile(dim);
        QCOMPARE(device->brightness(), 20);
        QCOMPARE(changed.size(), 3);
        deck->setBrightness(30); // changes what can be seen
        QCOMPARE(device->brightness(), 30);

        open();
        QCOMPARE(device->brightness(), 30);
        QCOMPARE(deck->profile().options.brightness, 30);
        deck->switchProfile(id);
        QCOMPARE(device->brightness(), 60);
        deck->setProfileOptions(dim, {.brightness = 10}); // not the one on the deck
        QCOMPARE(device->brightness(), 60);
        deck->switchProfile(dim);
        deck->setProfileOptions(dim, {});
        QCOMPARE(device->brightness(), 60);
        deck->setBrightness(50);
        deck->switchProfile(id);
        QCOMPARE(device->brightness(), 50);
    }

    void actionsChangeTheirKey()
    {
        deck->assign(0, u"t.plain"_s);
        const QString context = deck->instance(0)->context;
        const QImage before = device->keyImage(0);
        Q_EMIT backend->titleRequested(context, u"hello"_s, -1);
        const QImage titled = device->keyImage(0);
        QVERIFY(titled != before);
        KeyAppearance own;
        own.title = u"mine"_s;
        deck->setAppearance(0, 0, own);
        const QImage mine = device->keyImage(0);
        QVERIFY(mine != titled);
        Q_EMIT backend->titleRequested(context, u"other"_s, -1);
        QCOMPARE(device->keyImage(0), mine); // the user's title wins
        deck->setAppearance(0, 0, KeyAppearance());
        Q_EMIT backend->titleRequested(context, {}, -1);
        QCOMPARE(device->keyImage(0), before);
        Q_EMIT backend->titleRequested(u"stranger"_s, u"x"_s, -1);
        Q_EMIT backend->stateRequested(context, 7);
        QCOMPARE(deck->instance(0)->state, 0);

        Q_EMIT backend->feedbackRequested(context, true);
        QVERIFY(device->keyImage(0) != before);
        QTRY_COMPARE(device->keyImage(0), before);
    }

    void changesReachHiddenPages()
    {
        deck->assign(0, u"t.toggle"_s);
        const QString context = deck->instance(0)->context;
        deck->addPage();
        Q_EMIT backend->stateRequested(context, 1);
        Q_EMIT backend->settingsRequested(context, {{u"a"_s, 5}});
        deck->turnPage(1);
        QCOMPARE(deck->instance(0)->state, 1);
        QCOMPARE(deck->instance(0)->settings["a"_L1].toInt(), 5);
    }

    void editorSettings()
    {
        deck->assign(0, u"t.plain"_s);
        backend->log.clear();
        deck->setSettings(0, {{u"a"_s, 3}});
        deck->setSettings(0, {{u"a"_s, 3}});
        QCOMPARE(backend->log, QStringList{u"settings 3"_s});
    }

    void survivesRestart()
    {
        deck->assign(4, u"t.toggle"_s);
        const QString context = deck->instance(4)->context;
        KeyAppearance look;
        look.title = u"Größe 🎧"_s;
        look.style.color = QColor(1, 2, 3);
        look.style.alignment = TitleStyle::Alignment::Top;
        deck->setAppearance(4, 1, look);
        deck->setSettings(4, {{u"a"_s, 9}});
        deck->setBrightness(33);
        tap(4);
        deck->createProfile(u"Games"_s);
        deck->assign(0, CoreActions::Folder);
        const QString games = deck->profile().id;

        open();
        QCOMPARE(device->brightness(), 33);
        QCOMPARE(deck->profile().id, games);
        QCOMPARE(deck->profile().pages.size(), 2);
        for (const Profile &profile : deck->profiles()) {
            if (profile.id != games) {
                deck->switchProfile(profile.id);
                break;
            }
        }
        QCOMPARE(deck->instance(4)->context, context);
        QCOMPARE(deck->instance(4)->state, 1);
        QCOMPARE(deck->instance(4)->appearance.at(1), look);
        QCOMPARE(deck->instance(4)->settings["a"_L1].toInt(), 9);
    }

    void profileKeys()
    {
        const QString first = deck->profile().id;
        const QString second = deck->createProfile(u"Two"_s);
        deck->assign(0, DeckActions::SwitchProfile);
        tap(0); // not configured: shows an alert and stays
        QCOMPARE(deck->profile().id, second);
        deck->setSettings(0, {{u"profile"_s, first}});
        tap(0);
        QCOMPARE(deck->profile().id, first);
        QVERIFY(deck->removeProfile(second));
        QVERIFY(!deck->removeProfile(first));
        open();
        QCOMPARE(deck->profiles().size(), 1);
    }

    void brightnessKey()
    {
        deck->setBrightness(20);
        deck->assign(0, DeckActions::Brightness);
        deck->setSettings(0, {{u"mode"_s, u"decrease"_s}, {u"value"_s, 50}});
        tap(0);
        QCOMPARE(device->brightness(), 5);
    }

    void brokenProfileIsKept()
    {
        deck->assign(0, u"t.plain"_s);
        deck->saveNow();
        const QDir decks(dir->filePath(u"decks/fake-xl"_s));
        const QString name = decks.entryList({u"*.profile.json"_s}).value(0);
        deck.reset();
        QFile file(decks.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write("{ not json");
        file.close();
        open();
        QVERIFY(deck->page().keys.isEmpty());
        QCOMPARE(decks.entryList({u"*.broken-*"_s}).size(), 1);
    }

    void removedPluginKeepsItsKeys()
    {
        deck->assign(0, u"t.plain"_s);
        deck->setSettings(0, {{u"a"_s, 1}});
        registry->remove(u"test"_s);
        QVERIFY(deck->instance(0));
        tap(0);
        backend = static_cast<RecordingBackend *>(registry->add(std::make_unique<RecordingBackend>()));
        QCOMPARE(backend->log, QStringList{u"appear 0,0"_s});
        QCOMPARE(deck->instance(0)->settings["a"_L1].toInt(), 1);
    }

    void pasteGetsNewIdentity()
    {
        deck->assign(0, u"t.plain"_s);
        QVERIFY(deck->paste(1, *deck->instance(0)));
        QVERIFY(deck->instance(0)->context != deck->instance(1)->context);
        deck->assign(2, CoreActions::Folder);
        QVERIFY(!deck->paste(3, *deck->instance(2)));
    }

    void followsApps()
    {
        open();
        const QString first = deck->profile().id;
        const QString second = deck->createProfile(u"Second"_s);
        const QString game = deck->createProfile(u"Game"_s);
        deck->addApp(game, u"org.example.game"_s);
        deck->addApp(game, u"other.game"_s);
        QVERIFY(deck->switchProfile(second));

        deck->followApp({u"org.example.GAME"_s, u"x"_s});
        QCOMPARE(deck->profile().id, game);
        deck->followApp({u"org.example.text"_s});
        QCOMPARE(deck->profile().id, second); // the last one that is not linked
        deck->switchProfile(first);
        deck->followApp({u"org.example.text"_s});
        QCOMPARE(deck->profile().id, first); // the user's choice stays

        // Chosen by hand, a linked profile stays until another app comes to the front.
        deck->switchProfile(game);
        QCOMPARE(deck->profile().id, game);
        deck->followApp({});
        QCOMPARE(deck->profile().id, first);

        // The link survives a restart, which begins with a profile that is not linked.
        deck->followApp({u"other.game"_s});
        QCOMPARE(deck->profile().id, game);
        open();
        QCOMPARE(deck->profile().id, first);
        deck->followApp({u"other.game"_s});
        QCOMPARE(deck->profile().id, game);

        // An app that moves to another profile leaves the old one.
        deck->switchProfile(second);
        deck->addApp(second, u"other.game"_s);
        deck->switchProfile(first);
        deck->followApp({u"other.game"_s});
        QCOMPARE(deck->profile().id, second);
        deck->removeApp(second, u"other.game"_s);
        deck->switchProfile(first);
        deck->followApp({u"other.game"_s});
        QCOMPARE(deck->profile().id, first);

        // With every profile linked there is nowhere to go.
        deck->removeProfile(first);
        deck->removeProfile(second);
        QCOMPARE(deck->profile().id, game);
        deck->followApp({u"org.example.text"_s});
        QCOMPARE(deck->profile().id, game);
    }

    void screensaver()
    {
        deck->assign(4, u"t.plain"_s);
        deck->assign(5, u"t.plain"_s);
        QImage picture(300, 100, QImage::Format_RGB32);
        picture.fill(Qt::red);
        const QString path = dir->filePath(u"picture.png"_s);
        QVERIFY(picture.save(path));
        deck->setBrightness(60);
        QSignalSpy sleep(deck.get(), &DeckController::sleepChanged);

        // Dark, with a key still held down.
        device->press(4);
        deck->setScreensaver({.minutes = 0, .whenLocked = true, .picture = {}});
        backend->log.clear();
        deck->setLocked(true);
        QVERIFY(deck->isAsleep());
        QCOMPARE(sleep.size(), 1);
        QCOMPARE(device->brightness(), 0);
        QVERIFY(device->keyImage(5).isNull());
        device->release(4);
        QCOMPARE(backend->log, QStringList()); // nobody sees what it would do
        tap(5); // must do nothing on a locked computer
        QVERIFY(deck->isAsleep());
        QCOMPARE(backend->log.size(), 0);

        // What happens meanwhile shows in the editor, but not on the deck.
        const QString context = deck->instance(5)->context;
        QSignalSpy updated(deck.get(), &DeckController::keyUpdated);
        Q_EMIT backend->titleRequested(context, u"New"_s, -1);
        Q_EMIT backend->imageRequested(context, u"icon:tabler-help"_s, -1);
        QCOMPARE(updated.size(), 2);
        deck->setBrightness(50);
        deck->refresh(); // the computer slept as well
        QVERIFY(device->keyImage(5).isNull());
        QCOMPARE(device->brightness(), 0);

        deck->setScreensaver({.minutes = 0, .whenLocked = true, .picture = path});
        QCOMPARE(device->screenImage().size(), QSize(1024, 600));
        QCOMPARE(device->screenImage().pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(device->brightness(), 50);
        deck->setLocked(false);
        QVERIFY(!deck->isAsleep());
        QVERIFY(device->screenImage().isNull());
        QVERIFY(!device->keyImage(5).isNull());
        QVERIFY(!device->keyImage(31).isNull());

        // The first press only ends it.
        backend->log.clear();
        deck->previewScreensaver();
        QVERIFY(deck->isAsleep());
        tap(5);
        QVERIFY(!deck->isAsleep());
        QVERIFY(backend->log.isEmpty());
        tap(5);
        QCOMPARE(backend->log, (QStringList{u"down 0"_s, u"up 0"_s}));
    }

    void screensaverTiming()
    {
        const Screensaver off;
        const Screensaver on{.minutes = 1, .whenLocked = false, .picture = {}};
        deck->setIdleMinute(50ms);
        const auto stays = [this](bool asleep) {
            QTest::qWait(150);
            return deck->isAsleep() == asleep;
        };
        deck->setAway(true);
        QVERIFY(stays(false)); // it is off
        deck->setScreensaver(on);
        QTRY_VERIFY(deck->isAsleep());
        tap(0);
        QVERIFY(!deck->isAsleep());
        QTRY_VERIFY(deck->isAsleep()); // still nobody at the computer
        deck->setAway(false);
        QVERIFY(!deck->isAsleep());
        QVERIFY(stays(false));
        tap(0);
        QVERIFY(stays(false));
        deck->setAway(true);
        deck->setScreensaver(off);
        QVERIFY(stays(false));
    }

    void remembersOptions()
    {
        QImage picture(64, 64, QImage::Format_RGB32);
        picture.fill(Qt::blue);
        const QString path = dir->filePath(u"exit.png"_s);
        QVERIFY(picture.save(path));
        QVERIFY(device->exitImage().isNull());
        deck->setScreensaver({.minutes = 15, .whenLocked = true, .picture = path});
        deck->setExitPicture(path);
        QCOMPARE(device->exitImage().size(), QSize(1024, 600));
        open();
        QCOMPARE(deck->screensaver().minutes, 15);
        QVERIFY(deck->screensaver().whenLocked);
        QCOMPARE(deck->screensaver().picture, path);
        QCOMPARE(device->exitImage().pixelColor(500, 300), QColor(Qt::blue));
        QFile::remove(path); // the user may delete it
        open();
        QVERIFY(device->exitImage().isNull());
        deck->previewScreensaver();
        QVERIFY(device->screenImage().isNull());
        QVERIFY(device->brightness() > 0);
    }
};

QTEST_MAIN(TestDeckController)
#include "tst_deckcontroller.moc"
