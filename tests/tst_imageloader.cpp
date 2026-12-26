// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"
#include "core/keyrenderer.h"
#include "movinggif.h"

#include <QBuffer>
#include <QTemporaryDir>
#include <QImageWriter>
#include <QPainter>
#include <QTest>

using namespace Qt::StringLiterals;

static QByteArray encoded(const char *format, const QColor &color = Qt::red)
{
    QImage image(40, 40, QImage::Format_RGB32);
    image.fill(color);
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return data;
}

class TestImageLoader : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void references_data()
    {
        const QString svg = uR"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect width="10" height="10" fill="#ff0000"/></svg>)"_s;
        QTest::addColumn<QString>("reference");
        QTest::newRow("png") << u"data:image/png;base64,"_s + QString::fromLatin1(encoded("PNG").toBase64());
        QTest::newRow("jpeg labelled png") << u"data:image/png;base64,"_s + QString::fromLatin1(encoded("JPEG").toBase64());
        QTest::newRow("svg text") << svg;
        QTest::newRow("svg raw uri") << u"data:image/svg+xml;charset=utf8,"_s + svg;
        QTest::newRow("svg encoded uri") << u"data:image/svg+xml,"_s + QString::fromLatin1(QUrl::toPercentEncoding(svg));
        QTest::newRow("svg partly encoded") << u"data:image/svg+xml,"_s + QString(svg).replace(u'#', u"%23"_s);
        QTest::newRow("svg base64") << u"data:image/svg+xml;base64,"_s + QString::fromLatin1(svg.toUtf8().toBase64());
    }

    void references()
    {
        QFETCH(QString, reference);
        const QImage image = ImageLoader::load(reference, 72);
        QCOMPARE(image.size(), QSize(72, 72));
        QVERIFY(image.pixelColor(36, 36).red() > 240);
        QVERIFY(image.pixelColor(36, 36).blue() < 15);
        QCOMPARE(image.pixelColor(36, 36).alpha(), 255);
    }

    void animations()
    {
        const Animation moving = ImageLoader::loadAnimation(u"data:image/png;base64,"_s + QString::fromLatin1(MovingGif), 16);
        // The green one is too short for the deck, so blue takes over from it.
        QCOMPARE(moving.frames.size(), 3);
        QVERIFY(moving.isAnimated());
        QCOMPARE(moving.image(0).size(), QSize(16, 16));
        QCOMPARE(moving.image(0).pixelColor(8, 8), QColor(Qt::red));
        QCOMPARE(moving.image(1).pixelColor(8, 8), QColor(Qt::blue));
        QCOMPARE(moving.image(2).pixelColor(8, 8), QColor(Qt::yellow));
        QCOMPARE(moving.frames[0].duration, 120);
        QCOMPARE(moving.frames[1].duration, 60);
        QCOMPARE(moving.frames[2].duration, 100);

        const Animation still = ImageLoader::loadAnimation(u"data:image/png;base64,"_s + QString::fromLatin1(encoded("PNG").toBase64()), 16);
        QCOMPARE(still.frames.size(), 1);
        QCOMPARE(still.image().pixelColor(8, 8), QColor(Qt::red));
        for (const QString &nothing : {QString(), u"/nope"_s, u"data:image/gif;base64,R0lGODlh"_s}) {
            QVERIFY(ImageLoader::loadAnimation(nothing, 16).frames.isEmpty());
        }
    }

    void broken_data()
    {
        QTest::addColumn<QString>("reference");
        for (const auto text : {"", "data:", "data:image/png;base64,AAAA", "<svg", "/nope/nothing", "hello"}) {
            QTest::newRow(text) << QString::fromLatin1(text);
        }
    }

    void broken()
    {
        QFETCH(QString, reference);
        QVERIFY(ImageLoader::load(reference, 72).isNull());
    }

    void filesWithoutExtension()
    {
        QTemporaryDir dir;
        const auto write = [&dir](const QString &name, const QByteArray &data) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(data);
        };
        write(u"key.png"_s, encoded("PNG", Qt::blue));
        QCOMPARE(ImageLoader::load(dir.filePath(u"key"_s), 10).pixelColor(5, 5), QColor(Qt::blue));
        write(u"key@2x.png"_s, encoded("PNG", Qt::red));
        QCOMPARE(ImageLoader::load(dir.filePath(u"key"_s), 10).pixelColor(5, 5), QColor(Qt::red));
    }

    void renderer()
    {
        KeyRenderer::Key key;
        const QImage empty = KeyRenderer::render(key, 96);
        QCOMPARE(empty.size(), QSize(96, 96));
        QCOMPARE(empty.pixelColor(48, 48), QColor(Qt::black));
        key.title = u"A title that is far too long for a single key"_s;
        const QImage titled = KeyRenderer::render(key, 96);
        QVERIFY(titled != empty);
        for (int y = 0; y < 60; ++y) {
            QCOMPARE(titled.pixelColor(48, y), QColor(Qt::black)); // bottom aligned by default
        }
        key.style.visible = false;
        QCOMPARE(KeyRenderer::render(key, 96), empty);
        key.overlay = KeyRenderer::Overlay::Alert;
        QVERIFY(KeyRenderer::render(key, 96) != empty);
    }

    void darkSymbolsBecomeWhite_data()
    {
        QTest::addColumn<QString>("color");
        QTest::addColumn<QColor>("expected");
        QTest::newRow("dark grey") << u"#232629"_s << QColor(Qt::white);
        QTest::newRow("light grey") << u"#dddddd"_s << QColor(u"#dddddd"_s);
        QTest::newRow("dark blue") << u"#0000a0"_s << QColor(u"#0000a0"_s); // a real colour stays
    }

    void darkSymbolsBecomeWhite()
    {
        QFETCH(QString, color);
        QTemporaryDir dir;
        const QString path = dir.filePath(u"symbol.svg"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(u"<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16' viewBox='0 0 16 16'><rect x='4' y='4' width='8' height='8' fill='%1'/></svg>"_s.arg(color).toUtf8());
        file.close();
        const QImage image = ImageLoader::load("icon:"_L1 + path, 96);
        QVERIFY(!image.isNull());
        QTEST(image.pixelColor(48, 48), "expected");
        QCOMPARE(image.pixelColor(20, 20).alpha(), 0); // the background stays transparent
    }

    void darkPicturesStay()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"terminal.svg"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16' viewBox='0 0 16 16'><rect width='16' height='16' fill='#232629'/><rect x='4' y='4' width='3' height='3' fill='#fff'/></svg>");
        file.close();
        QCOMPARE(ImageLoader::load("icon:"_L1 + path, 96).pixelColor(60, 60), QColor(u"#232629"_s));
    }

    void photos()
    {
        QTemporaryDir dir;
        QImage photo(400, 200, QImage::Format_RGB32);
        photo.fill(Qt::red);
        QPainter painter(&photo);
        painter.fillRect(200, 0, 200, 200, Qt::blue);
        painter.end();
        const QString path = dir.filePath(u"photo.jpg"_s);
        QVERIFY(photo.save(path));
        const QImage filled = ImageLoader::loadPhoto(path, QSize(100, 100));
        QCOMPARE(filled.size(), QSize(100, 100));
        QVERIFY(filled.pixelColor(20, 50).red() > 200);
        QVERIFY(filled.pixelColor(80, 50).blue() > 200);

        // A phone held upright: the right side of the stored picture is the lower one.
        QImageWriter writer(path);
        writer.setTransformation(QImageIOHandler::TransformationRotate90);
        QVERIFY(writer.write(photo));
        const QImage turned = ImageLoader::loadPhoto(path, QSize(100, 60));
        QCOMPARE(turned.size(), QSize(100, 60));
        QVERIFY(turned.pixelColor(50, 5).red() > 200);
        QVERIFY(turned.pixelColor(50, 55).blue() > 200);

        QVERIFY(ImageLoader::loadPhoto(dir.filePath(u"missing.png"_s), QSize(9, 9)).isNull());
        QVERIFY(ImageLoader::loadPhoto({}, QSize(9, 9)).isNull());
    }
};

QTEST_MAIN(TestImageLoader)
#include "tst_imageloader.moc"
