// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"
#include "kde/programs.h"
#include "kde/systemactions.h"
#include "statistics.h"
#include "ui/sensormodel.h"

#include <QElapsedTimer>
#include <QRegularExpression>
#include <QSignalSpy>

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
        QVERIFY(keys.size() > 10 && keys.size() <= 31);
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
        QVERIFY(keys.size() <= 7);
        // Killing takes asking first.
        QVERIFY(std::ranges::none_of(keys, [](const ViewKey &key) { return key.id == "kill"_L1; }));
        QVERIFY(actions->viewBack(u"tasks"_s));
        QCOMPARE(texts(0).first(), u"CPU"_s);
        QVERIFY(!actions->viewBack(u"tasks"_s));
        actions->viewClosed(u"tasks"_s);
        keys.clear();
        QTest::qWait(1200);
        QVERIFY(keys.isEmpty());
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
