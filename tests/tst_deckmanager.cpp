// SPDX-License-Identifier: GPL-3.0-or-later
#include "actions/deckactions.h"
#include "core/coreactions.h"
#include "core/deckmanager.h"
#include "device/fakedevice.h"

#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

using namespace Qt::StringLiterals;

class TestDeckManager : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void unplugAndReplug()
    {
        QTemporaryDir dir;
        ProfileStore store(dir.path());
        ActionRegistry registry;
        registry.add(std::make_unique<DeckActions>());
        DeckManager manager(&store, &registry);

        manager.addVirtualDeck();
        DeckController *deck = manager.decks().value(0);
        QVERIFY(deck);
        QVERIFY(deck->assign(7, u"kachel.page.next"_s));
        deck->setBrightness(35);

        QSignalSpy removed(&manager, &DeckManager::deckRemoved);
        // Pulled out with a key held down and before the change was written to disk.
        auto *device = static_cast<FakeDevice *>(deck->device());
        device->press(7);
        Q_EMIT device->disconnected();
        QCOMPARE(manager.decks().size(), 1); // not deleted while the device is still emitting
        QTRY_COMPARE(removed.size(), 1);
        QVERIFY(manager.decks().isEmpty());

        manager.addVirtualDeck();
        deck = manager.decks().value(0);
        QVERIFY(deck->instance(7));
        QCOMPARE(deck->instance(7)->action, u"kachel.page.next"_s);
        device = static_cast<FakeDevice *>(deck->device());
        QCOMPARE(device->brightness(), 35);
        QVERIFY(!device->keyImage(7).isNull());
    }

    void deletedKeys()
    {
        QTemporaryDir dir;
        ProfileStore store(dir.path());
        ActionRegistry registry;
        registry.add(std::make_unique<DeckActions>());
        DeckManager manager(&store, &registry);
        manager.addVirtualDeck();
        DeckController *deck = manager.decks().value(0);
        const QString id = deck->device()->id();
        QVERIFY(deck->assign(7, u"kachel.page.next"_s));
        const QString context = deck->instance(7)->context;
        QVERIFY(!manager.isDeleted(context, id));
        deck->addPage(); // hides the key
        QVERIFY(!deck->instance(7) || deck->instance(7)->context != context);
        QVERIFY(!manager.isDeleted(context, id));
        deck->undo();
        deck->undo();
        QVERIFY(manager.isDeleted(context, id));
        deck->redo();
        QVERIFY(!manager.isDeleted(context, id));
        deck->undo();
        Q_EMIT deck->device()->disconnected();
        QTRY_VERIFY(manager.decks().isEmpty());
        QVERIFY(!manager.isDeleted(context, id));
    }

    void onlyTheLostDeckGoes()
    {
        QTemporaryDir dir;
        ProfileStore store(dir.path());
        ActionRegistry registry;
        DeckManager manager(&store, &registry);
        manager.addVirtualDeck();
        manager.addVirtualDeck();
        DeckController *first = manager.decks().value(0);
        DeckController *second = manager.decks().value(1);
        Q_EMIT first->device()->disconnected();
        QTRY_COMPARE(manager.decks().size(), 1);
        QCOMPARE(manager.decks().value(0), second);
    }

    void findsOtherUser()
    {
#ifndef Q_OS_LINUX
        QSKIP("Only Linux tells who uses a deck");
#endif
        QTemporaryFile file;
        QVERIFY(file.open());
        QCOMPARE(DeckManager::userOf(file.fileName()), QString()); // this process does not count
        QProcess other;
        other.setStandardInputFile(file.fileName());
        other.start(u"sleep"_s, {u"30"_s});
        QVERIFY(other.waitForStarted());
        QTRY_COMPARE(DeckManager::userOf(file.fileName()), u"sleep"_s);
        other.kill();
        QVERIFY(other.waitForFinished());
        QCOMPARE(DeckManager::userOf(file.fileName()), QString());
    }
};

QTEST_MAIN(TestDeckManager)

#include "tst_deckmanager.moc"
