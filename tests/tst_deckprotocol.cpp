// SPDX-License-Identifier: GPL-3.0-or-later
#include "device/deckprotocol.h"

#include <QTest>

using namespace DeckProtocol;

class TestDeckProtocol : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void imageHeader()
    {
        const auto reports = keyImageReports(5, QByteArray(ImageChunkSize + 300, 'x'));
        QCOMPARE(reports.size(), 2);
        QCOMPARE(reports[0].size(), OutputReportSize);
        QCOMPARE(reports[1].size(), OutputReportSize);
        QCOMPARE(reports[0].left(9), QByteArray::fromHex("02070500f803000078"));
        QCOMPARE(reports[1].left(9), QByteArray::fromHex("020705012c01010078"));
        QCOMPARE(reports[1].mid(ImageHeaderSize + 300), QByteArray(ImageChunkSize - 300, '\0'));
    }

    void exactChunkIsMarkedLast()
    {
        const auto reports = keyImageReports(0, QByteArray(ImageChunkSize, 'x'));
        QCOMPARE(reports.size(), 1);
        QCOMPARE(reports[0][3], '\x01');
    }

    void rejectsBadInput()
    {
        QVERIFY(keyImageReports(-1, "x").isEmpty());
        QVERIFY(keyImageReports(KeyCount, "x").isEmpty());
        QVERIFY(keyImageReports(0, {}).isEmpty());
    }

    void imageIsRotated()
    {
        QImage image(KeyPixels, KeyPixels, QImage::Format_RGB32);
        image.fill(Qt::black);
        for (int y = 0; y < 48; ++y) {
            for (int x = 0; x < 48; ++x) {
                image.setPixel(x, y, qRgb(255, 0, 0)); // top left
            }
        }
        const QImage decoded = QImage::fromData(encodeKeyImage(image), "JPEG");
        QCOMPARE(decoded.size(), QSize(KeyPixels, KeyPixels));
        QVERIFY(qRed(decoded.pixel(72, 72)) > 200); // bottom right
        QVERIFY(qRed(decoded.pixel(24, 24)) < 50);
    }

    void brightness()
    {
        QCOMPARE(brightnessReport(50).size(), FeatureReportSize);
        QCOMPARE(brightnessReport(50).left(4), QByteArray::fromHex("03083200"));
        QCOMPARE(brightnessReport(900).left(3), QByteArray::fromHex("030864"));
        QCOMPARE(brightnessReport(-1).left(3), QByteArray::fromHex("030800"));
    }

    void keyReport()
    {
        QByteArray report = QByteArray::fromHex("01002000") + QByteArray(508, '\0');
        report[4 + 31] = 1;
        const auto keys = parseKeyReport(report);
        QVERIFY(keys);
        QCOMPARE(keys->size(), KeyCount);
        QCOMPARE(keys->count(true), 1);
        QVERIFY(keys->at(31));
        QVERIFY(!parseKeyReport(report.left(10)));
        QVERIFY(!parseKeyReport(QByteArray::fromHex("0102")));
        QVERIFY(!parseKeyReport({}));
    }

    void serial()
    {
        QCOMPARE(parseSerial(QByteArray::fromHex("060c") + "AB12C3D45678" + QByteArray(18, '\0')), QStringLiteral("AB12C3D45678"));
        QCOMPARE(parseSerial({}), QString());
    }
};

QTEST_GUILESS_MAIN(TestDeckProtocol)
#include "tst_deckprotocol.moc"
