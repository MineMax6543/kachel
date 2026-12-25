// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginserver.h"

#include <QJsonDocument>
#include <QSignalSpy>
#include <QTest>
#include <QWebSocket>

using namespace Qt::StringLiterals;

class TestPluginServer : public QObject
{
    Q_OBJECT

    static void connectTo(QWebSocket &socket, const PluginServer &server)
    {
        QSignalSpy spy(&socket, &QWebSocket::connected);
        socket.open(QUrl(u"ws://127.0.0.1:%1"_s.arg(server.port())));
        QVERIFY(spy.wait());
    }

private Q_SLOTS:
    void talksAfterRegistering()
    {
        PluginServer server;
        QVERIFY(server.listen());
        server.expect(u"id1"_s, u"registerPlugin"_s);
        server.send(u"id1"_s, {{u"event"_s, u"early"_s}}); // nobody there yet: dropped

        QWebSocket socket;
        QSignalSpy texts(&socket, &QWebSocket::textMessageReceived);
        connectTo(socket, server);
        QVERIFY(!server.isRegistered(u"id1"_s));
        socket.sendTextMessage(uR"({"event":"registerPlugin","uuid":"id1"})"_s);
        QTRY_VERIFY(server.isRegistered(u"id1"_s));
        server.send(u"id1"_s, {{u"event"_s, u"first"_s}});
        QTRY_COMPARE(texts.size(), 1);
        QVERIFY(texts[0][0].toString().contains("first"_L1));

        QSignalSpy received(&server, &PluginServer::received);
        socket.sendTextMessage(uR"({"event":"showOk","context":"c"})"_s);
        QVERIFY(received.wait());
        QCOMPARE(received[0][0].toString(), u"id1"_s);

        QSignalSpy closed(&server, &PluginServer::closed);
        socket.close();
        QVERIFY(closed.wait());
        QVERIFY(!server.isRegistered(u"id1"_s));
    }

    void rejectsStrangers_data()
    {
        QTest::addColumn<QString>("message");
        QTest::newRow("unknown id") << uR"({"event":"registerPlugin","uuid":"other"})"_s;
        QTest::newRow("no id") << uR"({"event":"registerPlugin"})"_s;
        QTest::newRow("wrong event") << uR"({"event":"registerPropertyInspector","uuid":"id1"})"_s;
        QTest::newRow("no json") << u"hello"_s;
        QTest::newRow("command first") << uR"({"event":"openUrl","payload":{"url":"https://example.com"}})"_s;
    }

    void rejectsStrangers()
    {
        QFETCH(QString, message);
        PluginServer server;
        QVERIFY(server.listen());
        server.expect(u"id1"_s, u"registerPlugin"_s);
        QSignalSpy received(&server, &PluginServer::received);
        QWebSocket socket;
        connectTo(socket, server);
        QSignalSpy disconnected(&socket, &QWebSocket::disconnected);
        socket.sendTextMessage(message);
        QVERIFY(disconnected.wait());
        QVERIFY(received.isEmpty());
        QVERIFY(!server.isRegistered(u"id1"_s));
    }

    void rejectsSecondPeerWithSameId()
    {
        PluginServer server;
        QVERIFY(server.listen());
        server.expect(u"id1"_s, u"registerPlugin"_s);
        const QString registration = uR"({"event":"registerPlugin","uuid":"id1"})"_s;
        QWebSocket first;
        connectTo(first, server);
        first.sendTextMessage(registration);
        QTRY_VERIFY(server.isRegistered(u"id1"_s));
        QWebSocket second;
        connectTo(second, server);
        QSignalSpy disconnected(&second, &QWebSocket::disconnected);
        second.sendTextMessage(registration);
        QVERIFY(disconnected.wait());
        QVERIFY(server.isRegistered(u"id1"_s));
    }
};

QTEST_GUILESS_MAIN(TestPluginServer)
#include "tst_pluginserver.moc"
