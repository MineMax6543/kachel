// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginprotocol.h"

#include <QLocale>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPluginProtocol : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void keyEvents()
    {
        ActionEvent event;
        event.context = u"c"_s;
        event.action = u"a"_s;
        event.device = u"d"_s;
        event.column = 7;
        event.row = 3;
        event.state = 1;
        event.settings = {{u"x"_s, 1}};
        event.title = u"Hi"_s;
        event.style.bold = true;
        event.style.alignment = TitleStyle::Alignment::Top;

        const QJsonObject message = PluginProtocol::keyEvent("keyDown"_L1, event, true);
        QCOMPARE(message["event"_L1], u"keyDown"_s);
        QCOMPARE(message["context"_L1], u"c"_s);
        QCOMPARE(message["action"_L1], u"a"_s);
        QCOMPARE(message["device"_L1], u"d"_s);
        const QJsonObject payload = message["payload"_L1].toObject();
        QCOMPARE(payload["coordinates"_L1].toObject(), (QJsonObject{{u"column"_s, 7}, {u"row"_s, 3}}));
        QCOMPARE(payload["settings"_L1].toObject(), event.settings);
        QCOMPARE(payload["state"_L1], 1);
        QCOMPARE(payload["controller"_L1], u"Keypad"_s);
        QVERIFY(!PluginProtocol::keyEvent("keyDown"_L1, event, false)["payload"_L1].toObject().contains("state"_L1));

        const QJsonObject title = PluginProtocol::titleParametersDidChange(event, false)["payload"_L1].toObject();
        QCOMPARE(title["title"_L1], u"Hi"_s);
        const QJsonObject parameters = title["titleParameters"_L1].toObject();
        QCOMPARE(parameters["fontStyle"_L1], u"Bold"_s);
        QCOMPARE(parameters["titleAlignment"_L1], u"top"_s);
        QCOMPARE(parameters["titleColor"_L1], u"#ffffff"_s);
    }

    void languages_data()
    {
        QTest::addColumn<QString>("locale");
        QTest::addColumn<QString>("language");
        QTest::newRow("German") << u"de_AT"_s << u"de"_s;
        QTest::newRow("American") << u"en_US"_s << u"en"_s;
        QTest::newRow("Chinese") << u"zh_CN"_s << u"zh_CN"_s;
        QTest::newRow("Taiwan") << u"zh_TW"_s << u"zh_TW"_s;
        QTest::newRow("unsupported") << u"cs_CZ"_s << u"en"_s;
    }

    void languages()
    {
        QFETCH(QString, locale);
        QLocale::setDefault(QLocale(locale));
        QTEST(PluginProtocol::language(), "language");
        QLocale::setDefault(QLocale::c());
    }

    void deepLinks_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("plugin");
        QTest::addColumn<QString>("rest");
        QTest::newRow("path") << u"streamdeck://plugins/message/com.example.a/hello-world"_s << u"com.example.a"_s << u"hello-world"_s;
        QTest::newRow("query") << u"streamdeck://plugins/message/com.example.a?code=1%202&s=x#f"_s << u"com.example.a"_s << u"?code=1%202&s=x#f"_s;
        QTest::newRow("bare") << u"streamdeck://plugins/message/com.example.a"_s << u"com.example.a"_s << QString();
        QTest::newRow("no plugin") << u"streamdeck://plugins/message/"_s << QString() << QString();
        QTest::newRow("other") << u"https://plugins/message/com.example.a/x"_s << QString() << QString();
    }

    void deepLinks()
    {
        QFETCH(QString, plugin);
        QFETCH(QString, url);
        const auto link = PluginProtocol::parseDeepLink(QUrl(url));
        QCOMPARE(link.has_value(), !plugin.isEmpty());
        if (link) {
            QCOMPARE(link->plugin, plugin);
            QTEST(link->url, "rest");
        }
    }

    void onlyWebAddresses()
    {
        QVERIFY(PluginProtocol::mayOpen(QUrl(u"https://example.com/x"_s)));
        QVERIFY(PluginProtocol::mayOpen(QUrl(u"mailto:a@example.com"_s)));
        QVERIFY(!PluginProtocol::mayOpen(QUrl(u"file:///usr/bin/true"_s)));
        QVERIFY(!PluginProtocol::mayOpen(QUrl(u"/usr/bin/true"_s)));
        QVERIFY(!PluginProtocol::mayOpen(QUrl(u"steam://run/1"_s)));
        QVERIFY(!PluginProtocol::mayOpen(QUrl()));
    }
};

QTEST_GUILESS_MAIN(TestPluginProtocol)

#include "tst_pluginprotocol.moc"
