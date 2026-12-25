// SPDX-License-Identifier: GPL-3.0-or-later
// Experiment 1: numbers every key, turns a key green while it is held, logs presses.
#include "device/deckprotocol.h"
#include "device/hidrawdevice.h"

#include <QGuiApplication>
#include <QPainter>
#include <QTextStream>
#include <QTimer>

static QImage label(int key, const QColor &background)
{
    QImage image(96, 96, QImage::Format_RGB32);
    image.fill(background);
    QPainter p(&image);
    p.setPen(Qt::white);
    QFont font = p.font();
    font.setPixelSize(44);
    font.setBold(true);
    p.setFont(font);
    p.drawText(image.rect(), Qt::AlignCenter, QString::number(key));
    p.fillRect(0, 0, 20, 8, Qt::red); // marks the top left corner
    return image;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QTextStream out(stdout);
    const QStringList nodes = HidrawDevice::findNodes();
    out << "nodes: " << nodes.join(u' ') << Qt::endl;
    if (nodes.isEmpty()) {
        return 1;
    }
    QString error;
    auto device = HidrawDevice::open(nodes.first(), &error);
    if (!device) {
        out << error << Qt::endl;
        return 1;
    }
    out << "serial length " << device->id().size() << ", firmware " << device->firmware() << Qt::endl;
    device->setBrightness(60);
    const auto idle = [](int key) {
        return label(key, QColor::fromHsv(key * 11, 200, 110));
    };
    for (int i = 0; i < device->keyCount(); ++i) {
        device->setKeyImage(i, idle(i));
    }
    QObject::connect(device.get(), &DeckDevice::keyChanged, &app, [&](int key, bool pressed) {
        out << (pressed ? "down " : "up   ") << key << Qt::endl;
        device->setKeyImage(key, pressed ? label(key, Qt::darkGreen) : idle(key));
    });
    QObject::connect(device.get(), &DeckDevice::disconnected, &app, [&] {
        out << "disconnected" << Qt::endl;
        app.exit(2);
    });
    const int seconds = argc > 1 ? QByteArray(argv[1]).toInt() : 60;
    QTimer::singleShot(seconds * 1000, &app, &QCoreApplication::quit);
    return app.exec();
}
