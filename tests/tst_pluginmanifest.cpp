// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/pluginmanifest.h"

#include <QTest>

using Error = PluginManifest::Error;
using Kind = PluginManifest::Kind;

static QByteArray manifest(const QByteArray &extra)
{
    return R"({"Name":"Test","Actions":[{"UUID":"a.b.C","Name":"Act","States":[{"Image":"i","FontSize":"14"}]}],)" + extra + "}";
}

class TestPluginManifest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void errors_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<Error>("error");
        QTest::newRow("encrypted") << QByteArray("ELGATO\x01\x02\x03") << Error::Encrypted;
        QTest::newRow("empty") << QByteArray() << Error::Invalid;
        QTest::newRow("garbage") << QByteArray("{\"Name\":") << Error::Invalid;
        QTest::newRow("array") << QByteArray("[]") << Error::Invalid;
        QTest::newRow("no actions") << QByteArray(R"({"Name":"x","CodePath":"a.js"})") << Error::Invalid;
#ifdef Q_OS_WIN
        QTest::newRow("exe") << manifest(R"("CodePath":"plugin.exe")") << Error::None;
#else
        QTest::newRow("exe") << manifest(R"("CodePath":"plugin.exe")") << Error::WindowsOnly;
#endif
#ifdef Q_OS_LINUX
        QTest::newRow("exe and mac") << manifest(R"("CodePathWin":"p.exe","CodePathMac":"p")") << Error::WindowsOnly;
#else
        QTest::newRow("exe and mac") << manifest(R"("CodePathWin":"p.exe","CodePathMac":"p")") << Error::None;
#endif
        QTest::newRow("no code") << manifest(R"("Version":"1")") << Error::WindowsOnly;
        QTest::newRow("byte order mark") << "\xef\xbb\xbf" + manifest(R"("CodePath":"a.js")") << Error::None;
    }

    void errors()
    {
        QFETCH(QByteArray, json);
        QFETCH(Error, error);
        QCOMPARE(PluginManifest::parse(json, QStringLiteral("x.y")).error, error);
    }

    void kinds_data()
    {
        QTest::addColumn<QByteArray>("extra");
        QTest::addColumn<Kind>("kind");
        QTest::addColumn<QString>("path");
        QTest::newRow("node") << QByteArray(R"("CodePath":"bin/plugin.js")") << Kind::Node << QStringLiteral("bin/plugin.js");
        QTest::newRow("html") << QByteArray(R"("CodePath":"plugin.html")") << Kind::Html << QStringLiteral("plugin.html");
#ifdef Q_OS_WIN
        QTest::newRow("exe") << QByteArray(R"("CodePath":"a.exe","CodePathMac":"a.mjs")") << Kind::Native << QStringLiteral("a.exe");
#else
        QTest::newRow("script beside exe") << QByteArray(R"("CodePath":"a.exe","CodePathMac":"a.mjs")") << Kind::Node << QStringLiteral("a.mjs");
#endif
#ifdef Q_OS_LINUX
        QTest::newRow("linux wins") << QByteArray(R"("CodePath":"a.exe","CodePathLin":"bin/a")") << Kind::Native << QStringLiteral("bin/a");
#endif
    }

    void kinds()
    {
        QFETCH(QByteArray, extra);
        QFETCH(Kind, kind);
        QFETCH(QString, path);
        const auto result = PluginManifest::parse(manifest(extra), QStringLiteral("x.y"));
        QVERIFY(result);
        QCOMPARE(result.manifest.kind, kind);
        QCOMPARE(result.manifest.codePath, path);
    }

    void fields()
    {
        const auto result = PluginManifest::parse(manifest(R"("CodePath":"a.js","PropertyInspectorPath":"ui.html")"), QStringLiteral("x.y"));
        QVERIFY(result);
        QCOMPARE(result.manifest.uuid, QStringLiteral("x.y"));
        const ActionDefinition *action = result.manifest.action(QStringLiteral("A.B.c"));
        QVERIFY(action);
        QCOMPARE(action->propertyInspector, QStringLiteral("ui.html"));
        QCOMPARE(action->states.first().fontSize, 14);
        QVERIFY(action->supportsKeys);
        QVERIFY(!result.manifest.action(QStringLiteral("nope")));
    }
};

QTEST_GUILESS_MAIN(TestPluginManifest)
#include "tst_pluginmanifest.moc"
