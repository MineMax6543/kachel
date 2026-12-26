// SPDX-License-Identifier: GPL-3.0-or-later
#include "pluginhost/plugininstaller.h"

#include <QTemporaryDir>
#include <QTest>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

using Files = QList<std::pair<QString, QByteArray>>;

class TestPluginInstaller : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;
    int count = 0;

    static QByteArray manifest(const QByteArray &version = "1.0", const QByteArray &code = "bin/plugin.js")
    {
        QByteArray json = R"({"UUID":"com.example.a","Name":"A","Version":"VERSION","CodePath":"CODE","Actions":[{"UUID":"com.example.a.x","Name":"X"}]})";
        return json.replace("VERSION", version).replace("CODE", code);
    }

    QString pack(const Files &files, const QString &suffix = u"streamDeckPlugin"_s)
    {
        const QString path = dir.filePath(u"%1.%2"_s.arg(++count).arg(suffix));
        archive *zip = archive_write_new();
        archive_write_set_format_zip(zip);
        archive_write_open_filename(zip, QFile::encodeName(path).constData());
        for (const auto &[name, data] : files) {
            archive_entry *entry = archive_entry_new();
            archive_entry_set_pathname(entry, name.toUtf8().constData());
            archive_entry_set_filetype(entry, data.startsWith("link:") ? AE_IFLNK : AE_IFREG);
            if (data.startsWith("link:")) {
                archive_entry_set_symlink(entry, data.constData() + 5);
            }
            archive_entry_set_perm(entry, name.endsWith("helper"_L1) ? 0755 : 0644);
            archive_entry_set_size(entry, data.startsWith("link:") ? 0 : data.size());
            archive_write_header(zip, entry);
            if (!data.startsWith("link:")) {
                archive_write_data(zip, data.constData(), size_t(data.size()));
            }
            archive_entry_free(entry);
        }
        archive_write_free(zip);
        return path;
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private Q_SLOTS:
    void installAndUpdate()
    {
        const QDir plugins(dir.filePath(u"plugins"_s));
        const PluginPackage first = PluginInstaller::inspect(pack({
            {u"com.example.a.sdPlugin/manifest.json"_s, manifest()},
            {u"com.example.a.sdPlugin/bin/plugin.js"_s, "one"},
            {u"com.example.a.sdPlugin/bin/helper"_s, "x"},
            {u"com.example.a.sdPlugin/only-in-one.txt"_s, "x"},
            {u"__MACOSX/junk"_s, "x"},
        }));
        QCOMPARE(first.error, PluginPackage::Error::None);
        QCOMPARE(first.manifest.name, u"A"_s);
        QVERIFY(!plugins.exists()); // looking does not write anything

        QString error;
        const QString folder = PluginInstaller::install(first, plugins, &error);
        QCOMPARE(error, QString());
        QCOMPARE(folder, plugins.absoluteFilePath(u"com.example.a.sdPlugin"_s));
        QCOMPARE(read(folder + "/bin/plugin.js"_L1), "one");
        QVERIFY(QFileInfo(folder + "/bin/helper"_L1).isExecutable());
        QVERIFY(!QFileInfo(folder + "/bin/plugin.js"_L1).isExecutable());

        const PluginPackage second = PluginInstaller::inspect(pack({
            {u"com.example.a.sdPlugin/manifest.json"_s, manifest("2.0")},
            {u"com.example.a.sdPlugin/bin/plugin.js"_s, "two"},
        }));
        QCOMPARE(PluginInstaller::install(second, plugins, &error), folder);
        QCOMPARE(read(folder + "/bin/plugin.js"_L1), "two");
        QVERIFY(!QFileInfo::exists(folder + "/only-in-one.txt"_L1));
        // Nothing is left of the unpacking.
        QCOMPARE(plugins.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{u"com.example.a.sdPlugin"_s});
    }

    void failedUpdateKeepsOldVersion()
    {
        const QDir plugins(dir.filePath(u"kept"_s));
        const QString file = pack({{u"a.sdPlugin/manifest.json"_s, manifest()}, {u"a.sdPlugin/bin/plugin.js"_s, "one"}});
        const PluginPackage package = PluginInstaller::inspect(file);
        const QString folder = PluginInstaller::install(package, plugins);
        QVERIFY(!folder.isEmpty());
        // Swapped for something else after the user agreed.
        QFile::remove(file);
        QVERIFY(QFile::copy(pack({{u"a.sdPlugin/manifest.json"_s, "ELGATO"}}), file));
        QString error;
        QVERIFY(PluginInstaller::install(package, plugins, &error).isEmpty());
        QVERIFY(!error.isEmpty());
        QCOMPARE(read(folder + "/bin/plugin.js"_L1), "one");
    }

    void refuses_data()
    {
        using Error = PluginPackage::Error;
        QTest::addColumn<Files>("files");
        QTest::addColumn<PluginPackage::Error>("error");
        const auto m = u"a.sdPlugin/manifest.json"_s;
        const auto c = u"a.sdPlugin/bin/plugin.js"_s;
        QTest::newRow("empty") << Files{} << Error::Unreadable;
        QTest::newRow("no plugin") << Files{{u"readme.txt"_s, "x"}} << Error::Unreadable;
        QTest::newRow("two plugins") << Files{{m, manifest()}, {c, "x"}, {u"b.sdPlugin/manifest.json"_s, manifest()}} << Error::Unreadable;
        QTest::newRow("no manifest") << Files{{c, "x"}} << Error::Unreadable;
        QTest::newRow("program missing") << Files{{m, manifest()}} << Error::Unreadable;
        QTest::newRow("encrypted manifest") << Files{{m, "ELGATO\x01\x02"}, {c, "x"}} << Error::Encrypted;
        QTest::newRow("encrypted program") << Files{{m, manifest()}, {c, "ELGATO\x01"}} << Error::Encrypted;
        const auto d = u"a.sdPlugin/deck-apps.json"_s;
        QTest::newRow("deck apps") << Files{{d, "{}"}, {m, manifest()}, {c, "x"}} << Error::WrongSuffix;
        QTest::newRow("encrypted with deck apps") << Files{{d, "{}"}, {m, manifest()}, {c, "ELGATO\x01"}} << Error::Encrypted;
        QTest::newRow("Windows only") << Files{{m, manifest("1", "plugin.exe")}, {u"a.sdPlugin/plugin.exe"_s, "MZ"}} << Error::WindowsOnly;
        QTest::newRow("program outside") << Files{{m, manifest("1", "../../x.js")}, {c, "x"}} << Error::Unreadable;
        QTest::newRow("climbs out") << Files{{m, manifest()}, {c, "x"}, {u"a.sdPlugin/../../../escaped"_s, "x"}} << Error::Unsafe;
        QTest::newRow("climbs out first") << Files{{u"../escaped"_s, "x"}, {m, manifest()}, {c, "x"}} << Error::Unsafe;
        QTest::newRow("absolute file") << Files{{m, manifest()}, {c, "x"}, {u"/tmp/kachel-escaped"_s, "x"}} << Error::Unsafe;
        QTest::newRow("link") << Files{{m, manifest()}, {c, "x"}, {u"a.sdPlugin/home"_s, "link:/home"}} << Error::Unsafe;
        QTest::newRow("absolute program") << Files{{m, manifest("1", "/tmp/x.js")}, {c, "x"}} << Error::Unreadable;
    }

    void refuses()
    {
        QFETCH(Files, files);
        const PluginPackage package = PluginInstaller::inspect(pack(files));
        QTEST(package.error, "error");
        QVERIFY(PluginInstaller::install(package, QDir(dir.filePath(u"refused"_s))).isEmpty());
        QVERIFY(!QFileInfo::exists(dir.filePath(u"refused"_s)));
    }

    void ownSuffix()
    {
        const Files plain{{u"a.sdPlugin/manifest.json"_s, manifest()}, {u"a.sdPlugin/bin/plugin.js"_s, "x"}};
        const Files apps = plain + Files{{u"a.sdPlugin/deck-apps.json"_s, "{}"}};
        const QDir plugins(dir.filePath(u"own"_s));
        for (const QString &file : {pack(plain, u"kachelPlugin"_s), pack(apps, u"kachelPlugin"_s), pack(apps, u"KACHELPLUGIN"_s)}) {
            const PluginPackage package = PluginInstaller::inspect(file);
            QCOMPARE(package.error, PluginPackage::Error::None);
            QVERIFY(!PluginInstaller::install(package, plugins).isEmpty());
        }
        QVERIFY(plugins.exists(u"com.example.a.sdPlugin/deck-apps.json"_s));
    }

    void readsFilesFromElgatosTool()
    {
        // Has no sizes in the entry headers, see tests/plugins/make-streamed.py.
        const PluginPackage package = PluginInstaller::inspect(QStringLiteral(TEST_PLUGINS "/streamed.streamDeckPlugin"));
        QCOMPARE(package.detail, QString());
        QCOMPARE(package.error, PluginPackage::Error::None);
        const QString folder = PluginInstaller::install(package, QDir(dir.filePath(u"streamed"_s)));
        QCOMPARE(read(folder + "/plugin.js"_L1), read(QStringLiteral(TEST_PLUGINS "/dev.kachel.scripted.sdPlugin/plugin.js")));
    }

    void noticesForeignParts_data()
    {
        QTest::addColumn<QByteArray>("addon");
        QTest::addColumn<bool>("foreign");
        QTest::newRow("Windows") << QByteArray("MZ\x90") << true;
        QTest::newRow("Linux") << QByteArray("\x7f" "ELF\x02") << false;
    }

    void noticesForeignParts()
    {
        QFETCH(QByteArray, addon);
        const PluginPackage package = PluginInstaller::inspect(pack({{u"a.sdPlugin/manifest.json"_s, manifest()}, {u"a.sdPlugin/bin/plugin.js"_s, "x"}, {u"a.sdPlugin/bin/addon.node"_s, addon}}));
        QCOMPARE(package.error, PluginPackage::Error::None);
        QTEST(package.foreignParts, "foreign");
    }
};

QTEST_GUILESS_MAIN(TestPluginInstaller)

#include "tst_plugininstaller.moc"
