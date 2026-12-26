// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"
#include "kde/keyart.h"
#include "kde/programs.h"
#include "kde/systemactions.h"
#include "kde/taskmanager.h"
#include "statistics.h"
#include "ui/sensormodel.h"

#include <QPainter>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <cmath>

using namespace Qt::StringLiterals;

class TestSystemActions : public QObject
{
    Q_OBJECT

    Statistics statistics;
    std::unique_ptr<SystemActions> actions;
    QMap<QString, QString> images;

    static ActionEvent event(const QJsonObject &settings, const QString &context = u"key"_s)
    {
        ActionEvent event;
        event.context = context;
        event.action = SystemActions::Monitor;
        event.settings = settings;
        return event;
    }
    /** The label and the value on a key. */
    QStringList texts(const QString &context = u"key"_s) const
    {
        static const QRegularExpression text(u"<text [^>]*>([^<]*)</text>"_s);
        QStringList found;
        for (const auto &match : text.globalMatch(images[context])) {
            found.append(match.captured(1));
        }
        return found;
    }
    qsizetype points(const QString &context = u"key"_s) const
    {
        static const QRegularExpression line(u"<polyline points=\"([^\"]*)\""_s);
        const QString found = line.match(images[context]).captured(1);
        return found.isEmpty() ? 0 : found.count(u' ') + 1;
    }

private Q_SLOTS:
    void initTestCase()
    {
        if (!statistics.start()) {
            QSKIP("ksystemstats is not installed");
        }
    }

    void init()
    {
        images.clear();
        actions = std::make_unique<SystemActions>();
        connect(actions.get(), &ActionBackend::imageRequested, this, [this](const QString &context, const QString &image) {
            images[context] = image;
        });
    }

    void values()
    {
        actions->appear(event({}));
        QCOMPARE(texts(), QStringList({u"CPU"_s, u"–"_s}));
        actions->appear(event({{u"sensor"_s, u"memory/physical/used"_s}, {u"label"_s, u"A & <b>"_s}}, u"memory"_s));
        actions->appear(event({{u"sensor"_s, u"does/not/exist"_s}}, u"unknown"_s));
        actions->appear(event({{u"sensor"_s, u"os/kernel/name"_s}}, u"text"_s));
        static const QRegularExpression percent(u"^[0-9]+%$"_s);
        QTRY_VERIFY2(percent.match(texts().last()).hasMatch(), qPrintable(texts().last()));
        QTRY_VERIFY2(texts(u"memory"_s).last().endsWith("iB"_L1), qPrintable(texts(u"memory"_s).last()));
        QCOMPARE(texts(u"memory"_s).first(), u"A &amp; &lt;b&gt;"_s);
        QTRY_COMPARE(texts(u"text"_s).last(), u"Linux"_s);
        QCOMPARE(texts(u"unknown"_s).last(), u"–"_s);
        QTRY_VERIFY(points() >= 2);
        QCOMPARE(points(u"text"_s), 0);
        for (const QString &image : std::as_const(images)) {
            QVERIFY(!ImageLoader::load(image, 96).isNull());
        }
    }

    void historyStays()
    {
        actions->appear(event({}));
        QTRY_VERIFY(points() >= 3);
        const qsizetype before = points();
        actions->disappear(event({}));
        images.clear();
        actions->appear(event({}));
        QVERIFY(points() >= before);
        actions->settingsEdited(event({{u"graph"_s, false}}));
        QCOMPARE(points(), 0);
        QCOMPARE(texts().first(), u"CPU"_s);
    }

    void sensorList()
    {
        QElapsedTimer timer;
        timer.start();
        SensorModel model;
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QTRY_VERIFY(model.rowCount() > 50);
        const auto text = [&model](int row, int role) {
            return model.index(row, 0).data(role).toString();
        };
        qInfo() << timer.elapsed() << "ms," << model.rowCount() << "sensors," << resets.size() << "resets";
        QTRY_COMPARE(text(0, SensorModel::NameRole), u"CPU usage"_s);
        QCOMPARE(text(0, SensorModel::ItemIdRole), u"cpu/all/usage"_s);
        QTest::qWait(500);
        QVERIFY2(resets.size() < 5, qPrintable(QString::number(resets.size())));
        for (int row = 0; row < model.rowCount(); ++row) {
            QVERIFY(!text(row, SensorModel::NameRole).isEmpty());
            QVERIFY2(!text(row, SensorModel::GroupRole).isEmpty(), qPrintable(text(row, SensorModel::ItemIdRole) + text(row, SensorModel::NameRole)));
            QVERIFY(!text(row, SensorModel::ItemIdRole).contains(u'\\'));
        }
        timer.start();
        model.setFilterText(u"cpu usage"_s);
        qInfo() << "filter" << timer.elapsed() << "ms," << model.rowCount() << "left";
        QCOMPARE(text(0, SensorModel::ItemIdRole), u"cpu/all/usage"_s);
        model.setFilterText(u"nothing like this"_s);
        QCOMPARE(model.rowCount(), 0);
    }

    void programs()
    {
        const QString app = u"/user.slice/user-1000.slice/user@1000.service/app.slice/"_s;
        QCOMPARE(Programs::appOf(app + "app-zen@0860c80ff559.service"_L1), u"zen"_s);
        QCOMPARE(Programs::appOf(app + "app-discord.slice/app-discord-6343.scope"_L1), u"discord"_s);
        QCOMPARE(Programs::appOf(app + "app-flatpak-org.gimp.GIMP-1234.scope"_L1), u"org.gimp.GIMP"_s);
        QCOMPARE(Programs::appOf(app + "app-arch\\x2dupdate\\x2dtray@autostart.service"_L1), u"arch-update-tray"_s);
        QCOMPARE(Programs::appOf(app + "app-org.kde.konsole-99.scope/tab(100).scope"_L1), u"org.kde.konsole"_s);
        QCOMPARE(Programs::appOf(app + "app-dbus\\x2d:1.2.slice/dbus-:1.2-org.kde.kwalletd6@0.service"_L1), QString());
        QCOMPARE(Programs::appOf(u"/user.slice/user-1000.slice/user@1000.service/session.slice/plasma-kwin_wayland.service"_s), QString());

        Programs programs;
        programs.update();
        const auto own = std::ranges::find_if(programs.all(), [](const Programs::Program &program) {
            return program.processes.contains(QCoreApplication::applicationPid());
        });
        QVERIFY(own != programs.all().end());
        QVERIFY(own->memory > 0 && own->memory < programs.totalMemory() && !own->roots.isEmpty());
        // Never itself, or what is no app.
        QVERIFY(!Programs::mayEnd(*own));
        const QString id = own->id;
        QVERIFY(!programs.end(id, true));
        QVERIFY(!programs.end(u"process:systemd"_s, false));
        QVERIFY(!programs.end(u"app:does.not.exist"_s, false));
    }

    void programDisk()
    {
        QTemporaryDir directory(u"/var/tmp/kachel-XXXXXX"_s); // unlike /tmp, not in memory
        QFile file(directory.filePath(u"file"_s));
        QVERIFY(file.open(QFile::WriteOnly));
        file.write("The first rate of a program that never wrote before is always 0.");
        file.flush();
        Programs programs;
        programs.update();
        QElapsedTimer timer;
        timer.start();
        file.write(QByteArray(32 * 1024 * 1024, 'x'));
        file.flush();
        QTest::qWait(1000 - timer.elapsed());
        const qint64 elapsed = timer.elapsed();
        programs.update();
        const auto own = std::ranges::find_if(programs.all(), [](const Programs::Program &program) {
            return program.processes.contains(QCoreApplication::applicationPid());
        });
        QVERIFY(own != programs.all().end());
        qInfo() << own->disk / 1024 / 1024 << "MiB/s after" << elapsed << "ms";
        const double expected = 32.0 * 1024 * 1024 / (double(elapsed) / 1000) * 0.4; // the first measurement counts four tenths
        QVERIFY(own->disk > expected * 0.7 && own->disk < expected * 1.3);
    }

    void taskManager()
    {
        QList<ViewKey> keys;
        connect(actions.get(), &ActionBackend::viewRequested, this, [&keys](const QString &, const QList<ViewKey> &shown) {
            keys = shown;
        });
        const auto texts = [&keys, this](int index) {
            images[u"view"_s] = keys.value(index).image;
            return this->texts(u"view"_s);
        };
        ActionEvent press = event({}, u"tasks"_s);
        press.action = SystemActions::Tasks;
        actions->appear(press);
        QVERIFY(images.isEmpty());
        actions->keyDown(press);
        QVERIFY(keys.size() > 10 && keys.size() <= 56);
        QCOMPARE(texts(0).first(), u"CPU"_s);
        QTRY_VERIFY(texts(0).last().endsWith(u'%'));
        for (const ViewKey &key : std::as_const(keys)) {
            QVERIFY(!key.name.isEmpty() && !ImageLoader::load(key.image, 96).isNull());
        }
        actions->viewKeyDown(u"tasks"_s, u"sort"_s);
        QCOMPARE(texts(6).last(), u"Memory"_s);
        QVERIFY2(texts(7).first().endsWith("iB"_L1), qPrintable(texts(7).first()));
        const QString program = keys.at(7).name;
        actions->viewKeyDown(u"tasks"_s, keys.at(7).id);
        QCOMPARE(keys.first().name, program);
        QCOMPARE(keys.size(), 28);
        QCOMPARE(std::ranges::count_if(keys, [](const ViewKey &key) { return key.id.startsWith("strip:"_L1); }), 14);
        // Killing takes asking first.
        QVERIFY(std::ranges::none_of(keys, [](const ViewKey &key) { return key.id == "kill"_L1; }));
        QVERIFY(actions->viewBack(u"tasks"_s));
        QCOMPARE(texts(0).first(), u"CPU"_s);
        int apps = 0;
        const QList<ViewKey> all = keys;
        for (const ViewKey &key : all) {
            if (key.id.startsWith("program:"_L1)) {
                actions->viewKeyDown(u"tasks"_s, key.id); // only looks
                const qsizetype quit = std::ranges::find(keys, u"end"_s, &ViewKey::id) - keys.begin();
                QVERIFY(quit == keys.size() || quit == 5); // the seventh key with the one that leads back
                QCOMPARE(keys.value(8).id, u"program-disk"_s);
                apps += quit == 5;
                QVERIFY(actions->viewBack(u"tasks"_s));
            }
        }
        qInfo() << apps << "apps could be quit";
        QVERIFY(!actions->viewBack(u"tasks"_s));
        actions->viewClosed(u"tasks"_s);
        keys.clear();
        QTest::qWait(1200);
        QVERIFY(keys.isEmpty());
    }

    void taskManagerPages()
    {
        // Plasma's library starts one to learn which programs use a card of NVIDIA.
        const auto helpers = [] {
            QProcess pgrep;
            pgrep.start(u"pgrep"_s, {u"-P"_s, QString::number(QCoreApplication::applicationPid()), u"nvidia-smi"_s});
            pgrep.waitForFinished();
            return pgrep.readAllStandardOutput().split('\n').size() - 1;
        };
        qsizetype helped = 0;
        QList<ViewKey> keys;
        connect(actions.get(), &ActionBackend::viewRequested, this, [&keys](const QString &, const QList<ViewKey> &shown) {
            keys = shown;
        });
        ActionEvent press = event({}, u"tasks"_s);
        press.action = SystemActions::Tasks;
        actions->keyDown(press);
        QTest::qWait(500); // for the list of devices
        const auto has = [&keys](const QString &start) {
            return std::ranges::any_of(keys, [&start](const ViewKey &key) { return key.id.startsWith(start); });
        };
        QStringList firsts{keys.first().id};
        for (const QString &page : {u"cpu"_s, u"memory"_s, u"gpu"_s, u"disk"_s, u"network"_s}) {
            actions->viewKeyDown(u"tasks"_s, page);
            if (page == "gpu"_L1 && keys.first().id == "cpu"_L1) {
                qInfo("no graphics card that Plasma can measure");
                continue;
            }
            QVERIFY(!firsts.contains(keys.first().id)); // or a small deck would not go back to its start
            firsts.append(keys.first().id);
            QTRY_VERIFY(std::ranges::none_of(keys, [this](const ViewKey &key) {
                images[u"view"_s] = key.image;
                return !key.id.isEmpty() && this->texts(u"view"_s).contains(u"–"_s);
            }));
            // Two measurements, for what programs did in between.
            if (page == "gpu"_L1 || page == "disk"_L1) {
                (void)QTest::qWaitFor([&has] { return has(u"program:"_s); }, 8000); // there may be none
            }
            helped = std::max(helped, helpers());
            for (qsizetype i = 0; i < keys.size(); ++i) {
                QVERIFY(keys[i].id.isEmpty() || (!keys[i].name.isEmpty() && !ImageLoader::load(keys[i].image, 96).isNull()));
                // Nobody should quit a program by pressing it twice.
                QVERIFY(i >= TaskManager::FirstProgram || !keys[i].id.startsWith("program:"_L1));
            }
            qInfo() << page << keys.size() << "keys," << std::ranges::count_if(keys, [](const ViewKey &key) { return key.id.startsWith("program:"_L1); }) << "programs";
            if (page == "memory"_L1) {
                const QString first = keys.first().id;
                const auto open = std::ranges::find_if(keys, [](const ViewKey &key) { return key.id.startsWith("program:"_L1); });
                QVERIFY(open != keys.end());
                actions->viewKeyDown(u"tasks"_s, open->id);
                QCOMPARE(keys.first().id, u"name"_s);
                QVERIFY(actions->viewBack(u"tasks"_s));
                QCOMPARE(keys.first().id, first);
            }
            QVERIFY(page != "cpu"_L1 || has(u"cpu/cpu0/"_s));
            QVERIFY(actions->viewBack(u"tasks"_s));
            QCOMPARE(keys.first().id, u"cpu"_s);
        }
        actions->viewClosed(u"tasks"_s);
        qInfo() << helped << "helpers";
        QTRY_COMPARE(helpers(), 0);
    }

    void graphOverKeys()
    {
        KeyArt::Strip strip{u"CPU"_s, u"42%"_s, u"Peak 97%"_s, u"#3daee9"_s, {}, 120};
        for (int i = 0; i < 120; ++i) {
            strip.history.append(0.5 + 0.45 * std::sin(i / 9.0));
        }
        const QStringList keys = KeyArt::strip(strip, 8);
        QCOMPARE(keys.size(), 8);
        QImage row(8 * 120 - 24, 96, QImage::Format_RGB32);
        row.fill(Qt::darkGray);
        QPainter painter(&row);
        for (int i = 0; i < 8; ++i) {
            const QImage key = ImageLoader::load(keys[i], 96);
            QVERIFY(!key.isNull());
            QVERIFY(key.pixelColor(1, 90).blue() > 60 && key.pixelColor(94, 90).blue() > 60); // no gap at the edges
            painter.drawImage(i * 120, 0, key);
        }
        painter.end();
        if (const QString folder = qEnvironmentVariable("KACHEL_SHOTS"); !folder.isEmpty()) {
            row.save(folder + "/strip.png"_L1);
        }
        // Long values become smaller instead of being cut off.
        QImage values(4 * 96, 96, QImage::Format_RGB32);
        QPainter all(&values);
        int column = 0;
        for (const QString &value : {u"30,7 MiB"_s, u"85,6 MiB/s"_s, u"1.011 KiB/s"_s, u"1023,9 MiB/s"_s}) {
            strip.value = value;
            const QString first = KeyArt::strip(strip, 7).first();
            QVERIFY2(first.contains(u'>' + value + u'<'), qPrintable(value));
            const QImage key = ImageLoader::load(first, 96);
            all.drawImage(96 * column++, 0, key);
        }
        all.end();
        if (const QString folder = qEnvironmentVariable("KACHEL_SHOTS"); !folder.isEmpty()) {
            values.save(folder + "/strip-values.png"_L1);
        }
        // A new graph begins at the right.
        strip.history = {0.5, 0.5, 0.5};
        const QStringList young = KeyArt::strip(strip, 8);
        QCOMPARE(ImageLoader::load(young[3], 96).pixelColor(48, 80), QColor(Qt::black));
        QVERIFY(ImageLoader::load(young[7], 96).pixelColor(94, 80).blue() > 60);
        strip.history.clear();
        QVERIFY(!ImageLoader::load(KeyArt::strip(strip, 9).last(), 96).isNull());
    }

    void drawing()
    {
        // Long values become smaller instead of being cut off.
        SystemActions::Graph graph{u"Download"_s, u"1023.9 MiB/s"_s, {0, 1, 0.5}, u"#ff0000"_s};
        const QImage image = ImageLoader::load(SystemActions::draw(graph), 96);
        QVERIFY(!image.isNull());
        for (int y = 0; y < 75; ++y) {
            QCOMPARE(image.pixelColor(1, y), QColor(Qt::black));
        }
        QVERIFY(image.pixelColor(95, 90).red() > 60); // the newest is on the right
        QCOMPARE(image.pixelColor(50, 94), QColor(Qt::black));
    }
};

QTEST_MAIN(TestSystemActions)

#include "tst_systemactions.moc"
