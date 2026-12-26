// SPDX-License-Identifier: GPL-3.0-or-later
// With KACHEL_PROFILES set to a folder, also reads all *.streamDeckProfile files in it.
#include "actions/deckactions.h"
#include "actions/multiactions.h"
#include "core/actionregistry.h"
#include "core/coreactions.h"
#include "core/profilestore.h"
#include "import/elgatoprofile.h"
#include "device/fakedevice.h"
#include "fakemixer.h"
#include "kde/desktopactions.h"
#include "kde/mediaactions.h"

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#include <archive.h>
#include <archive_entry.h>

using namespace Qt::StringLiterals;

namespace
{
const QString PageA = u"57bff300-b8ee-42cd-b258-e663feef6010"_s; // from a file made by Elgato
const QString PageB = u"7df86d5b-80da-4f5b-9869-3bc60257e98d"_s;
const QString Folder = u"a9d052ed-aecf-4fee-9679-a49821768d17"_s;
const QString ProfileId = u"1D353DEE-4CD5-4C36-9188-915322B7D288"_s;

QByteArray picture(QColor color)
{
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(color);
    QBuffer buffer;
    image.save(&buffer, "PNG");
    return buffer.data();
}

QJsonObject action(const QString &uuid, const QJsonObject &settings = {}, const QJsonObject &state = {})
{
    return {{u"UUID"_s, uuid}, {u"Name"_s, uuid.section(u'.', -1)}, {u"Settings"_s, settings}, {u"State"_s, 0}, {u"States"_s, QJsonArray{state}}};
}

QJsonObject builtIn(const QString &name, const QJsonObject &settings = {}, const QJsonObject &state = {})
{
    return action("com.elgato.streamdeck."_L1 + name, settings, state);
}

QByteArray json(const QJsonObject &object)
{
    return QJsonDocument(object).toJson();
}

QByteArray page(const QJsonObject &actions)
{
    return json({{u"Controllers"_s, QJsonArray{QJsonObject{{u"Type"_s, u"Encoder"_s}, {u"Actions"_s, QJsonObject{{u"0,0"_s, action(u"dial"_s)}}}},
                                               QJsonObject{{u"Type"_s, u"Keypad"_s}, {u"Actions"_s, actions}}}}});
}

QJsonObject hotkey(int key, bool control, bool shift, bool alt, bool meta, int windowsKey = 0)
{
    const QJsonObject none{{u"KeyCtrl"_s, false}, {u"QTKeyCode"_s, 33554431}, {u"VKeyCode"_s, -1}};
    const QJsonObject used{{u"KeyCtrl"_s, control}, {u"KeyShift"_s, shift}, {u"KeyOption"_s, alt}, {u"KeyCmd"_s, meta}, {u"QTKeyCode"_s, key}, {u"VKeyCode"_s, windowsKey}};
    return {{u"Hotkeys"_s, QJsonArray{used, none, none}}};
}
}

class TestElgatoProfile : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;
    std::unique_ptr<ProfileStore> store;
    FakeMixer mixer;
    ActionRegistry registry;

    QString pack(const QList<std::pair<QString, QByteArray>> &files) const
    {
        const QString path = dir->filePath(u"test.streamDeckProfile"_s);
        archive *zip = archive_write_new();
        archive_write_set_format_zip(zip);
        archive_write_open_filename(zip, QFile::encodeName(path).constData());
        for (const auto &[name, data] : files) {
            archive_entry *entry = archive_entry_new();
            archive_entry_set_pathname(entry, name.toUtf8().constData());
            archive_entry_set_size(entry, data.size());
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, 0644);
            archive_write_header(zip, entry);
            archive_write_data(zip, data.constData(), size_t(data.size()));
            archive_entry_free(entry);
        }
        archive_write_close(zip);
        archive_write_free(zip);
        return path;
    }
    ElgatoProfile read(const QString &file, const QString &model = u"xl"_s) const
    {
        return ElgatoProfile::read(file, FakeDevice(model), registry, *store);
    }

private Q_SLOTS:
    void initTestCase()
    {
        registry.add(std::make_unique<DeckActions>());
        registry.add(std::make_unique<MultiActions>());
        registry.add(std::make_unique<DesktopActions>(QString()));
        registry.add(std::make_unique<MediaActions>(&mixer));
    }

    void init()
    {
        dir = std::make_unique<QTemporaryDir>();
        store = std::make_unique<ProfileStore>(dir->filePath(u"store"_s));
    }

    void folderNames()
    {
        // Pairs from files made by Elgato's app.
        QCOMPARE(ElgatoProfile::folderName(u"57bff300-b8ee-42cd-b258-e663feef6010"_s), u"AVWW605OTP1CRCIOSPHWTRR020Z"_s);
        QCOMPARE(ElgatoProfile::folderName(u"c317824e-7a08-470e-85db-da16997e7d4f"_s), u"OCBO4JJQ113GT1ERR8B9IWJT9SZ"_s);
    }

    void hotkeys_data()
    {
        QTest::addColumn<QJsonObject>("settings");
        QTest::addColumn<QString>("keys");
        QTest::newRow("control c") << hotkey('C', true, false, false, false) << u"Ctrl+C"_s;
        QTest::newRow("all") << hotkey(Qt::Key_F5, true, true, true, true) << u"Meta+Ctrl+Alt+Shift+F5"_s;
        QTest::newRow("number") << hotkey('1', false, false, false, false, 0x31) << u"1"_s;
        QTest::newRow("number pad") << hotkey('1', false, false, false, false, 0x61) << u"Num+1"_s;
        QTest::newRow("empty") << hotkey(33554431, false, false, false, false, -1) << QString();
        QTest::newRow("damaged") << QJsonObject{{u"Hotkeys"_s, 3}} << QString();
    }
    void hotkeys()
    {
        QFETCH(QJsonObject, settings);
        const auto translation = ElgatoProfile::translate(u"com.elgato.streamdeck.system.hotkey"_s, settings);
        QVERIFY(translation);
        QCOMPARE(translation->action, u"kachel.hotkey"_s);
        QTEST(translation->settings["keys"_L1].toString(), "keys");
    }

    void translationsExist()
    {
        // All targets are really provided by something.
        for (const auto name : {"system.hotkey"_L1, "system.text"_L1, "system.website"_L1, "system.open"_L1, "system.multimedia"_L1, "system.keybrightness"_L1, "page.next"_L1, "page.previous"_L1,
                                "profile.rotate"_L1, "profile.openchild"_L1, "profile.backtoparent"_L1}) {
            for (int choice = 0; choice < 7; ++choice) {
                const auto translation = ElgatoProfile::translate("com.elgato.streamdeck."_L1 + name, {{u"actionIdx"_s, choice}});
                QVERIFY(translation);
                QVERIFY2(registry.find(translation->action), qPrintable(translation->action));
            }
        }
        QCOMPARE(ElgatoProfile::translate(u"com.elgato.streamdeck.system.multimedia"_s, {{u"actionIdx"_s, 5}})->settings["command"_L1].toString(), u"up"_s);
    }

    void version2()
    {
        const QString root = ProfileId + ".sdProfile/"_L1;
        const auto folder = [&root](const QString &id) {
            return root + "Profiles/"_L1 + ElgatoProfile::folderName(id) + u'/';
        };
        const QJsonObject look{{u"Title"_s, u"More\nThings"_s}, {u"TitleAlignment"_s, u"top"_s}, {u"TitleColor"_s, u"#ff0000"_s}, {u"FontSize"_s, 7}, {u"FontStyle"_s, u"Bold"_s}, {u"FontUnderline"_s, true}, {u"ShowTitle"_s, false}, {u"Image"_s, u"Images/ABC.png"_s}};
        QJsonObject second = builtIn(u"system.website"_s, {{u"path"_s, u"https://kde.org"_s}});
        second[u"OverrideState"_s] = 3; // more than it has
        QJsonObject multi = builtIn(u"multiactions.routine2"_s);
        multi[u"Actions"_s] = QJsonArray{
            QJsonObject{{u"Actions"_s, QJsonArray{action(u"org.example.thing"_s, {}), builtIn(u"multiactions.delay"_s, {{u"delay"_s, 250}}), builtIn(u"profile.openchild"_s)}}},
            QJsonObject{{u"Actions"_s, QJsonArray{second}}},
        };
        const ElgatoProfile result = read(pack({
            {root + "manifest.json"_L1, json({{u"Name"_s, u"Work"_s}, {u"Version"_s, u"2.0"_s}, {u"Pages"_s, QJsonObject{{u"Default"_s, u"0380e03b-4ce8-471b-a475-8d5bdde8c490"_s}, {u"Pages"_s, QJsonArray{PageB, PageA}}}}})},
            {folder(PageA) + "manifest.json"_L1, page({{u"0,0"_s, builtIn(u"page.previous"_s)}})},
            {folder(PageB) + "manifest.json"_L1, page({
                {u"7,3"_s, builtIn(u"profile.openchild"_s, {{u"ProfileUUID"_s, Folder}}, look)},
                {u"1,0"_s, builtIn(u"system.text"_s, {{u"pastedText"_s, u"/h1"_s}, {u"isSendingEnter"_s, true}})},
                {u"2,0"_s, builtIn(u"system.open"_s, {{u"path"_s, u"\"C:\\Program Files\\a.exe\""_s}})},
                {u"3,0"_s, multi},
                {u"6,0"_s, builtIn(u"keys.logic"_s)},
                {u"4,0"_s, action(u"org.example.thing"_s, {{u"value"_s, 5}})},
                {u"8,0"_s, builtIn(u"page.next"_s)},
            })},
            {folder(PageB) + "Images/ABC.png"_L1, picture(Qt::green)},
            {folder(Folder) + "manifest.json"_L1, page({{u"0,0"_s, builtIn(u"profile.backtoparent"_s)}, {u"5,1"_s, builtIn(u"system.website"_s, {{u"path"_s, u"https://kde.org"_s}})}})},
        }));
        QCOMPARE(result.error, ElgatoProfile::Error::None);
        QCOMPARE(result.profiles.size(), 1);
        const Profile &profile = result.profiles.first();
        QCOMPARE(profile.id, ProfileId.toLower());
        QCOMPARE(profile.name, u"Work"_s);
        QCOMPARE(profile.pageOrder().size(), 2);
        QCOMPARE(profile.pages.size(), 3);
        QCOMPARE(result.keys, 9);
        QCOMPARE(result.outside, 4); // a key, and the dial of every page
        QCOMPARE(result.unsupported, (QMap<QString, int>{{u"logic"_s, 1}}));
        QCOMPARE(result.plugins, (QMap<QString, int>{{u"thing"_s, 2}}));

        const Page &first = *profile.page(profile.pageOrder().at(0));
        QCOMPARE(first.keys[1].action, u"kachel.text"_s);
        const ActionInstance made = first.keys[3];
        QCOMPARE(made.action, CoreActions::MultiSwitch);
        QCOMPARE(made.steps.size(), 3);
        QCOMPARE(made.steps[0].action, u"org.example.thing"_s);
        QCOMPARE(made.steps[1].settings["duration"_L1].toInt(), 250);
        QCOMPARE(made.steps[2].action, u"kachel.website"_s);
        QCOMPARE(made.steps[2].lane, 1);
        QCOMPARE(made.steps[2].state, 0);
        QCOMPARE(first.keys[1].settings, (QJsonObject{{u"text"_s, u"/h1"_s}, {u"enter"_s, true}}));
        QCOMPARE(first.keys[2].settings["path"_L1].toString(), u"C:\\Program Files\\a.exe"_s);
        QCOMPARE(first.keys[4].action, u"org.example.thing"_s);
        QCOMPARE(first.keys[4].settings["value"_L1].toInt(), 5);
        const ActionInstance opener = first.keys[31];
        QCOMPARE(opener.action, CoreActions::Folder);
        const KeyAppearance appearance = opener.appearance.first();
        QCOMPARE(appearance.title, u"More\nThings"_s);
        QCOMPARE(appearance.style, (TitleStyle{.visible = false, .alignment = TitleStyle::Alignment::Top, .color = Qt::red, .family = {}, .size = 7, .bold = true, .italic = false, .underline = true}));
        QCOMPARE(QImage(appearance.image).pixelColor(4, 4), QColor(Qt::green));

        const Page *inside = profile.page(opener.settings[CoreActions::FolderPage].toString());
        QVERIFY(inside);
        QCOMPARE(inside->parent, first.id);
        QCOMPARE(inside->keys[0].action, CoreActions::Back);
        QCOMPARE(inside->keys[13].settings["url"_L1].toString(), u"https://kde.org"_s);
        QCOMPARE(profile.page(profile.pageOrder().at(1))->keys[0].action, DeckActions::PreviousPage);
    }

    void version1()
    {
        // Older apps wrote backslashes on Windows, and chained the pages.
        const QString root = ProfileId + ".sdProfile\\"_L1;
        const auto folder = [&root](const QString &id) {
            return root + "Profiles\\"_L1 + id.toUpper() + ".sdProfile\\"_L1;
        };
        const QJsonObject look{{u"Title"_s, u"A"_s}, {u"TitleAlignment"_s, QString()}, {u"TitleColor"_s, QString()}, {u"TitleShow"_s, u"hide"_s}, {u"FSize"_s, u"10"_s}, {u"FStyle"_s, u"Italic"_s}, {u"FUnderline"_s, u"on"_s}, {u"Image"_s, u"state0.png"_s}};
        const ElgatoProfile result = read(pack({
            {root + "manifest.json"_L1, json({{u"Name"_s, u"Old"_s}, {u"Version"_s, u"1.0"_s}, {u"DeviceModel"_s, u"20GAT9901"_s}, {u"Actions"_s, QJsonObject{
                {u"2,1"_s, builtIn(u"system.hotkey"_s, hotkey('A', true, false, false, false), look)},
                {u"0,0"_s, builtIn(u"profile.openchild"_s, {{u"ProfileUUID"_s, Folder.toUpper()}})},
                {u"7,3"_s, builtIn(u"page.next"_s, {{u"ProfileUUID"_s, PageB.toUpper()}})},
            }}})},
            {root + "2,1\\CustomImages\\state0.png"_L1, picture(Qt::blue)},
            {folder(Folder) + "manifest.json"_L1, json({{u"Name"_s, QString()}, {u"Version"_s, u"1.0"_s}, {u"Actions"_s, QJsonObject{{u"1,0"_s, builtIn(u"system.keybrightness"_s, {{u"actionIdx"_s, 4}})}}}})},
            {folder(PageB) + "manifest.json"_L1, json({{u"Name"_s, QString()}, {u"Version"_s, u"1.0"_s}, {u"Actions"_s, QJsonObject{{u"0,3"_s, builtIn(u"page.previous"_s)}}}})},
        }));
        QCOMPARE(result.error, ElgatoProfile::Error::None);
        QCOMPARE(result.profiles.size(), 1);
        const Profile &profile = result.profiles.first();
        QCOMPARE(profile.pageOrder().size(), 2);
        const Page &first = *profile.page(profile.pageOrder().at(0));
        QCOMPARE(first.keys[10].settings["keys"_L1].toString(), u"Ctrl+A"_s);
        const KeyAppearance appearance = first.keys[10].appearance.first();
        QCOMPARE(appearance.style, (TitleStyle{.visible = false, .alignment = TitleStyle::Alignment::Bottom, .color = Qt::white, .family = {}, .size = 10, .bold = false, .italic = true, .underline = true}));
        QCOMPARE(QImage(appearance.image).pixelColor(4, 4), QColor(Qt::blue));
        const Page *inside = profile.page(first.keys[0].settings[CoreActions::FolderPage].toString());
        QVERIFY(inside);
        QCOMPARE(inside->keys[0].action, CoreActions::Back); // was missing in the file
        QCOMPARE(inside->keys[1].settings, (QJsonObject{{u"mode"_s, u"set"_s}, {u"value"_s, 50}}));
        QCOMPARE(profile.page(profile.pageOrder().at(1))->keys[24].action, DeckActions::PreviousPage);
    }

    void version3WithSeveralProfiles()
    {
        const auto profile = [](const QString &id, const QString &name, const QJsonObject &actions) {
            const QString root = "Profiles/"_L1 + id + ".sdProfile/"_L1;
            return QList<std::pair<QString, QByteArray>>{
                {root + "manifest.json"_L1, json({{u"Name"_s, name}, {u"Version"_s, u"3.0"_s}, {u"Pages"_s, QJsonObject{{u"Current"_s, u"00000000-0000-0000-0000-000000000000"_s}, {u"Pages"_s, QJsonArray{PageA}}}}})},
                {root + "Profiles/"_L1 + PageA.toUpper() + "/manifest.json"_L1, page(actions)},
            };
        };
        const QString other = u"0F77BAE7-9BAC-4FD6-90B5-BB5FE8498829"_s;
        const ElgatoProfile result = read(pack(QList<std::pair<QString, QByteArray>>{{u"package.json"_s, "{}"}} //
                                               + profile(ProfileId, u"One"_s, {{u"0,0"_s, builtIn(u"profile.rotate"_s, {{u"ProfileUUID"_s, other}})}}) //
                                               + profile(other, u"Two"_s, {{u"0,0"_s, builtIn(u"system.hotkey"_s, hotkey('B', false, false, false, false))}})));
        QCOMPARE(result.error, ElgatoProfile::Error::None);
        QCOMPARE(result.profiles.size(), 2);
        const Profile &two = result.profiles.at(0);
        const Profile &one = result.profiles.at(1);
        QCOMPARE(one.name, u"One"_s);
        QCOMPARE(one.pages.first().keys[0].settings["profile"_L1].toString(), two.id);
    }

    void strangeFiles()
    {
        QFile nonsense(dir->filePath(u"nonsense.streamDeckProfile"_s));
        QVERIFY(nonsense.open(QIODevice::WriteOnly) && nonsense.write("nonsense") > 0);
        nonsense.close();
        QCOMPARE(read(nonsense.fileName()).error, ElgatoProfile::Error::Unreadable);
        QCOMPARE(read(pack({{u"hello.txt"_s, "x"}})).error, ElgatoProfile::Error::Unreadable);
        QCOMPARE(read(pack({{u"../a.sdProfile/manifest.json"_s, "{}"}})).error, ElgatoProfile::Error::Unsafe);
        QCOMPARE(read(pack({{u"..\\a.sdProfile\\manifest.json"_s, "{}"}})).error, ElgatoProfile::Error::Unsafe);

        // A folder that contains itself, and one that does not exist.
        const QString root = ProfileId + ".sdProfile/"_L1;
        const ElgatoProfile loop = read(pack({
            {root + "manifest.json"_L1, json({{u"Pages"_s, QJsonObject{{u"Pages"_s, QJsonArray{PageA, PageA, PageB}}}}})},
            {root + "Profiles/"_L1 + PageA + "/manifest.json"_L1, page({{u"1,0"_s, builtIn(u"profile.openchild"_s, {{u"ProfileUUID"_s, PageA}})}, {u"2,0"_s, builtIn(u"profile.openchild"_s, {{u"ProfileUUID"_s, PageB}})}, {u"-1,0"_s, builtIn(u"page.next"_s)}, {u"x"_s, 5}})},
        }));
        QCOMPARE(loop.error, ElgatoProfile::Error::None);
        QCOMPARE(loop.profiles.first().pageOrder().size(), 1);
    }

    void realFiles()
    {
        const QDir samples(qEnvironmentVariable("KACHEL_PROFILES"));
        if (!qEnvironmentVariableIsSet("KACHEL_PROFILES")) {
            QSKIP("KACHEL_PROFILES is not set");
        }
        const QStringList names = samples.entryList(QDir::Files);
        for (const QString &name : names) {
            const ElgatoProfile result = read(samples.filePath(name));
            int pictures = 0;
            int texts = 0;
            int hotkeys = 0;
            int pages = 0;
            for (const Profile &profile : result.profiles) {
                pages += int(profile.pages.size());
                for (const Page &page : profile.pages) {
                    for (const ActionInstance &key : page.keys) {
                        pictures += !key.appearance.first().image.isEmpty();
                        texts += !key.appearance.first().title.isEmpty();
                        hotkeys += !key.settings["keys"_L1].toString().isEmpty();
                    }
                }
            }
            qInfo().noquote() << name.right(60) << int(result.error) << result.detail << "| keys" << result.keys << "outside" << result.outside << "pages" << pages << "pictures" << pictures << "titles" << texts << "hotkeys"
                              << hotkeys << result.unsupported << result.plugins;
            QCOMPARE(result.error, ElgatoProfile::Error::None);
        }
    }
};

QTEST_MAIN(TestElgatoProfile)

#include "tst_elgatoprofile.moc"
