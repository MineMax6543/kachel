// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a bus of its own with made-up media players and a made-up sound server.
#include "fakemixer.h"
#include "kde/mediaactions.h"

#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QImage>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QThread>

using namespace Qt::StringLiterals;

class FakePlayer : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mpris.MediaPlayer2.Player")
    Q_PROPERTY(QString PlaybackStatus MEMBER status)
    Q_PROPERTY(QVariantMap Metadata MEMBER metadata)
public:
    explicit FakePlayer(const QString &playerName)
        : name(playerName)
        , bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus, playerName))
    {
        bus.registerObject(u"/org/mpris/MediaPlayer2"_s, this, QDBusConnection::ExportAllProperties | QDBusConnection::ExportScriptableSlots);
        bus.registerService("org.mpris.MediaPlayer2."_L1 + name);
    }
    ~FakePlayer() override
    {
        bus.unregisterService("org.mpris.MediaPlayer2."_L1 + name);
        QDBusConnection::disconnectFromBus(name);
    }
    void set(const QString &newStatus, const QString &title, const QString &cover = {})
    {
        status = newStatus;
        metadata = {{u"xesam:title"_s, title}, {u"xesam:artist"_s, QStringList{u"Someone"_s}}, {u"mpris:artUrl"_s, cover}};
        QDBusMessage signal = QDBusMessage::createSignal(u"/org/mpris/MediaPlayer2"_s, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s);
        signal.setArguments({u"org.mpris.MediaPlayer2.Player"_s, QVariantMap{{u"PlaybackStatus"_s, status}, {u"Metadata"_s, metadata}}, QStringList()});
        bus.send(signal);
    }

    const QString name;
    QDBusConnection bus;
    QString status = u"Stopped"_s;
    QVariantMap metadata;
    QStringList log;

public Q_SLOTS:
    Q_SCRIPTABLE void PlayPause()
    {
        log << u"PlayPause"_s;
    }
    Q_SCRIPTABLE void Next()
    {
        log << u"Next"_s;
    }
    Q_SCRIPTABLE void Previous()
    {
        log << u"Previous"_s;
    }
};

class TestMediaActions : public QObject
{
    Q_OBJECT

    std::unique_ptr<FakeMixer> mixer;
    std::unique_ptr<MediaActions> actions;
    QMap<QString, QString> images;
    QMap<QString, QString> titles;

    static ActionEvent event(QLatin1StringView action, const QJsonObject &settings, const QString &context = u"key"_s)
    {
        ActionEvent event;
        event.context = context;
        event.action = action;
        event.settings = settings;
        return event;
    }

private Q_SLOTS:
    void init()
    {
        mixer = std::make_unique<FakeMixer>();
        actions = std::make_unique<MediaActions>(mixer.get());
        images.clear();
        titles.clear();
        connect(actions.get(), &ActionBackend::imageRequested, this, [this](const QString &context, const QString &image) {
            images[context] = image;
        });
        connect(actions.get(), &ActionBackend::titleRequested, this, [this](const QString &context, const QString &title) {
            titles[context] = title;
        });
    }

    void volume()
    {
        const ActionEvent up = event(MediaActions::Volume, {});
        actions->appear(up);
        QCOMPARE(titles[u"key"_s], u"40%"_s);
        actions->keyDown(up);
        actions->keyUp(up);
        QCOMPARE(titles[u"key"_s], u"45%"_s);

        const auto press = [this](const QJsonObject &settings) {
            actions->keyDown(event(MediaActions::Volume, settings));
            actions->keyUp(event(MediaActions::Volume, settings));
        };
        press({{u"command"_s, u"mute"_s}});
        QCOMPARE(titles[u"key"_s], u"Muted"_s);
        QCOMPARE(images[u"key"_s], u"icon:tabler-volume-off"_s);
        press({{u"command"_s, u"down"_s}, {u"value"_s, 50}});
        QCOMPARE(mixer->levels[AudioMixer::Output].percent, 0);
        QVERIFY(mixer->levels[AudioMixer::Output].muted);
        press({{u"command"_s, u"up"_s}, {u"value"_s, 1}}); // louder means audible
        QVERIFY(!mixer->levels[AudioMixer::Output].muted);
        press({{u"command"_s, u"set"_s}, {u"value"_s, 98}});
        press({});
        QCOMPARE(mixer->levels[AudioMixer::Output].percent, 100);
        mixer->levels[AudioMixer::Output].percent = 130;
        press({});
        QCOMPARE(mixer->levels[AudioMixer::Output].percent, 130);

        press({{u"target"_s, u"input"_s}, {u"command"_s, u"mute"_s}});
        QVERIFY(mixer->levels[AudioMixer::Input].muted);
        press({{u"target"_s, u"Music"_s}, {u"command"_s, u"down"_s}});
        QCOMPARE(mixer->levels[u"Music"_s].percent, 95);

        QSignalSpy feedback(actions.get(), &ActionBackend::feedbackRequested);
        press({{u"target"_s, u"Silent"_s}});
        QCOMPARE(feedback.size(), 1);
        actions->settingsEdited(event(MediaActions::Volume, {{u"target"_s, u"Silent"_s}}));
        QCOMPARE(titles[u"key"_s], u"–"_s);
    }

    void dials()
    {
        QJsonObject strip;
        connect(actions.get(), &ActionBackend::stripRequested, this, [&strip](const QString &, const QJsonObject &values) {
            strip = values;
        });
        ActionEvent dial = event(MediaActions::Volume, {});
        dial.isDial = true;
        actions->appear(dial);
        QCOMPARE(strip["indicator"_L1].toInt(), 40);
        actions->dialTurned(dial, 3, false);
        QCOMPARE(mixer->levels[AudioMixer::Output].percent, 46);
        actions->dialTurned(dial, -1, false);
        QCOMPARE(strip["value"_L1].toString(), u"44%"_s);
        actions->keyDown(dial);
        actions->keyUp(dial);
        QVERIFY(mixer->levels[AudioMixer::Output].muted);
        QCOMPARE(strip["indicator"_L1].toInt(), 0);
        actions->dialTouched(dial, false, {});
        QVERIFY(!mixer->levels[AudioMixer::Output].muted);
        QVERIFY(titles.isEmpty()); // the title above a dial belongs to the user

        FakePlayer player(u"dial"_s);
        player.set(u"Playing"_s, u"Song"_s);
        ActionEvent now = event(MediaActions::NowPlaying, {}, u"now"_s);
        now.isDial = true;
        actions->appear(now);
        QTRY_COMPARE(strip["title"_L1].toString(), u"Song"_s);
        actions->dialTurned(now, 1, false);
        actions->dialTurned(now, -2, false);
        actions->keyDown(now);
        QTRY_COMPARE(player.log, (QStringList{u"Next"_s, u"Previous"_s, u"PlayPause"_s}));
    }

    void holdToRepeat()
    {
        const ActionEvent up = event(MediaActions::Volume, {{u"value"_s, 1}});
        actions->appear(up);
        actions->keyDown(up);
        QTRY_VERIFY(mixer->levels[AudioMixer::Output].percent >= 43);
        actions->keyUp(up);
        const int percent = mixer->levels[AudioMixer::Output].percent;
        QTest::qWait(200);
        QCOMPARE(mixer->levels[AudioMixer::Output].percent, percent);
    }

    void players()
    {
        const ActionEvent toggle = event(MediaActions::Media, {}, u"toggle"_s);
        const ActionEvent next = event(MediaActions::Media, {{u"command"_s, u"next"_s}}, u"next"_s);
        const ActionEvent now = event(MediaActions::NowPlaying, {}, u"now"_s);
        FakePlayer first(u"first"_s);
        first.set(u"Paused"_s, u"One"_s);
        actions->appear(toggle);
        actions->appear(next);
        actions->appear(now);
        QCOMPARE(images[u"next"_s], u"icon:tabler-player-skip-forward"_s);
        QTRY_COMPARE(titles[u"now"_s], u"One"_s);
        QCOMPARE(images[u"toggle"_s], u"icon:tabler-player-play"_s);

        FakePlayer second(u"second"_s); // one that comes later
        second.set(u"Playing"_s, u"Two"_s);
        QTRY_COMPARE(titles[u"now"_s], u"Two"_s);
        QCOMPARE(images[u"toggle"_s], u"icon:tabler-player-pause"_s);
        actions->keyDown(next);
        QTRY_COMPARE(second.log, QStringList{u"Next"_s});
        second.set(u"Paused"_s, u"Two"_s); // still the one that played last
        QTRY_COMPARE(images[u"toggle"_s], u"icon:tabler-player-play"_s);
        QCOMPARE(titles[u"now"_s], u"Two"_s);
        first.set(u"Playing"_s, u"One"_s);
        QTRY_COMPARE(titles[u"now"_s], u"One"_s);
        actions->keyDown(now);
        QTRY_COMPARE(first.log, QStringList{u"PlayPause"_s});
        actions->settingsEdited(event(MediaActions::NowPlaying, {{u"showTitle"_s, false}}, u"now"_s));
        QCOMPARE(titles[u"now"_s], QString());
    }

    void playerGoesAway()
    {
        const ActionEvent now = event(MediaActions::NowPlaying, {}, u"now"_s);
        actions->appear(now);
        {
            FakePlayer player(u"short"_s);
            player.set(u"Playing"_s, u"Brief"_s);
            QTRY_COMPARE(titles[u"now"_s], u"Brief"_s);
        }
        QTRY_COMPARE(titles[u"now"_s], QString());
        QSignalSpy feedback(actions.get(), &ActionBackend::feedbackRequested);
        actions->keyDown(now);
        QCOMPARE(feedback.size(), 1);
    }

    void covers()
    {
        QImage picture(4, 4, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QBuffer buffer;
        picture.save(&buffer, "PNG");
        const QByteArray png = buffer.data();
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&server, png] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket, png] {
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nConnection: close\r\nContent-Length: " + QByteArray::number(png.size()) + "\r\n\r\n" + png);
                socket->disconnectFromHost();
            });
        });

        actions->appear(event(MediaActions::NowPlaying, {}, u"now"_s));
        FakePlayer player(u"covers"_s);
        player.set(u"Playing"_s, u"A"_s, u"file:///tmp/it%27s%20here.png"_s);
        QTRY_COMPARE(images[u"now"_s], u"/tmp/it's here.png"_s);
        player.set(u"Playing"_s, u"B"_s, u"http://127.0.0.1:%1/cover"_s.arg(server.serverPort()));
        QTRY_COMPARE(images[u"now"_s], "data:image/png;base64,"_L1 + QString::fromLatin1(png.toBase64()));
        player.set(u"Playing"_s, u"C"_s);
        QTRY_COMPARE(images[u"now"_s], QString());
    }
};

QTEST_MAIN(TestMediaActions)

#include "tst_mediaactions.moc"
