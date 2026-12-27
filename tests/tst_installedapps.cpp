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

    QTemporaryDir m_home;

private Q_SLOTS:
    void initTestCase()
    {
        // A desktop without a menu file, as GNOME on Debian: only Plasma and some others bring one.
        qputenv("XDG_DATA_DIRS", m_home.filePath(u"share"_s).toUtf8());
        qputenv("XDG_DATA_HOME", m_home.filePath(u"data"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", m_home.filePath(u"etc"_s).toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(u"config"_s).toUtf8());
        qputenv("XDG_CACHE_HOME", m_home.filePath(u"cache"_s).toUtf8());
        write(m_home.filePath(u"share/applications/org.example.Editor.desktop"_s),
              "[Desktop Entry]\nType=Application\nName=Editor\nExec=true\nIcon=editor\nCategories=Utility;\nStartupWMClass=the-editor\n");
        write(m_home.filePath(u"share/applications/hidden.desktop"_s), "[Desktop Entry]\nType=Application\nName=Hidden\nExec=true\nNoDisplay=true\n");
    }

    void withoutMenuFile()
    {
        const auto apps = InstalledApps::all();
        QCOMPARE(apps.size(), 1);
        QCOMPARE(apps[0].id, u"org.example.Editor"_s);
        QCOMPARE(apps[0].name, u"Editor"_s);
        QCOMPARE(InstalledApps::find(u"org.example.Editor"_s).icon, u"editor"_s);
        QVERIFY(InstalledApps::idsForWindow({}, u"The-Editor"_s).contains(u"org.example.Editor"_s));
    }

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
        QCOMPARE(InstalledApps::idsForWindow(u"org.example.unknown.desktop"_s, u"Unknown"_s), (QStringList{u"org.example.unknown"_s, u"Unknown"_s, u"unknown"_s}));
        QCOMPARE(InstalledApps::idsForWindow({}, {}), QStringList());
    }
};

QTEST_GUILESS_MAIN(TestInstalledApps)

#include "tst_installedapps.moc"
