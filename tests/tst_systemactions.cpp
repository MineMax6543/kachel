// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"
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
