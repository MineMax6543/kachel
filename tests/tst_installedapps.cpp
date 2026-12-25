// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/installedapps.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestInstalledApps : public QObject
{
    Q_OBJECT

    static void write(const QString &path, const QByteArray &text)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write(text) == text.size());
    }

private Q_SLOTS:
    void steamGames()
    {
        QTemporaryDir dir;
        const QString steam = dir.filePath(u"Steam"_s);
        const QString second = dir.filePath(u"Games 2/Library"_s);
        write(steam + "/steamapps/libraryfolders.vdf"_L1, "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" + steam.toUtf8() + "\"\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + second.toUtf8() + "\"\n\t}\n}\n");
        write(steam + "/steamapps/appmanifest_1.acf"_L1, "\"AppState\"\n{\n\t\"appid\"\t\t\"1\"\n\t\"name\"\t\t\"Proton 9.0\"\n}\n");
        write(second + "/steamapps/appmanifest_42.acf"_L1, "\"AppState\"\n{\n\t\"appid\"\t\t\"42\"\n\t\"name\"\t\t\"The \\\"Game\\\"\"\n}\n");
        write(second + "/steamapps/appmanifest_43.acf"_L1, "damaged");
        const auto games = InstalledApps::steamGames(steam);
        QCOMPARE(games.size(), 1);
        QCOMPARE(games[0].id, u"steam_app_42"_s);
        QCOMPARE(games[0].name, u"The \"Game\""_s);
        QVERIFY(InstalledApps::steamGames(dir.filePath(u"missing"_s)).isEmpty());
    }

    void unknownApp()
    {
        QCOMPARE(InstalledApps::find(u"org.example.unknown"_s).name, u"org.example.unknown"_s);
        QCOMPARE(InstalledApps::idsForWindow(u"org.example.unknown.desktop"_s, u"Unknown"_s), (QStringList{u"org.example.unknown"_s, u"Unknown"_s}));
        QCOMPARE(InstalledApps::idsForWindow({}, {}), QStringList());
    }
};

QTEST_GUILESS_MAIN(TestInstalledApps)

#include "tst_installedapps.moc"
