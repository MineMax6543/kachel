// SPDX-License-Identifier: GPL-3.0-or-later
#include "kde/soundactions.h"

#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>

using namespace Qt::StringLiterals;

class TestSoundActions : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;

    /** A file in which nothing can be heard. */
    QString silence(const QString &name, int milliseconds) const
    {
        constexpr int Rate = 8000;
        const quint32 size = quint32(Rate * milliseconds / 1000 * 2);
        QByteArray header("RIFF----WAVEfmt ----------------------data----", 44);
        const auto put = [&header](int at, auto value) {
            qToLittleEndian(value, header.data() + at);
        };
        put(4, quint32(36 + size));
        put(16, quint32(16));
        put(20, quint16(1));
        put(22, quint16(1));
        put(24, quint32(Rate));
        put(28, quint32(Rate * 2));
        put(32, quint16(2));
        put(34, quint16(16));
        header.replace(36, 4, "data");
        put(40, size);
        QFile file(dir.filePath(name));
        (void)file.open(QIODevice::WriteOnly);
        file.write(header + QByteArray(size, '\0'));
        return file.fileName();
    }

    static ActionEvent event(const QJsonObject &settings, QLatin1StringView action = SoundActions::Play)
    {
        ActionEvent event;
        event.context = u"key"_s;
        event.action = action;
        event.settings = settings;
        return event;
    }

    /** Programs that play on the sound server of this test. */
    static qsizetype streams()
    {
        QProcess process;
        process.start(u"pactl"_s, {u"list"_s, u"short"_s, u"sink-inputs"_s});
        process.waitForFinished();
        return process.readAllStandardOutput().count('\n');
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Without it, this would be heard by whoever runs the tests.
        QVERIFY(qEnvironmentVariableIsSet("KACHEL_SOUND_SERVER"));
        QTRY_VERIFY(streams() > 0);
    }

    void playsToTheEnd()
    {
        SoundActions actions;
        QSignalSpy pictures(&actions, &ActionBackend::imageRequested);
        const ActionEvent key = event({{u"path"_s, silence(u"short.wav"_s, 200)}, {u"volume"_s, 50}});
        actions.appear(key);
        actions.keyDown(key);
        QCOMPARE(actions.playing(), 1);
        QCOMPARE(pictures.last()[1].toString(), u"icon:tabler-player-stop"_s);
        QTRY_COMPARE_WITH_TIMEOUT(actions.playing(), 0, 10000);
        QCOMPARE(pictures.last()[1].toString(), QString());
    }

    void pressedAgain()
    {
        SoundActions actions;
        const QString file = silence(u"long.wav"_s, 60000);
        const auto press = [&](const QString &again) {
            actions.keyDown(event({{u"path"_s, file}, {u"again"_s, again}}));
            return actions.playing();
        };
        const qsizetype others = streams();
        QCOMPARE(press(u"restart"_s), 1);
        QTRY_COMPARE(streams(), others + 1);
        QCOMPARE(press(u"restart"_s), 1);
        QCOMPARE(press(u"overlap"_s), 2);
        QCOMPARE(press(u"stop"_s), 0);
        QCOMPARE(press(u"stop"_s), 1);
        actions.keyDown(event({}, SoundActions::StopAll));
        QCOMPARE(actions.playing(), 0);
    }

    void unreadable()
    {
        SoundActions actions;
        QSignalSpy feedback(&actions, &ActionBackend::feedbackRequested);
        actions.keyDown(event({{u"path"_s, dir.filePath(u"missing.wav"_s)}}));
        QCOMPARE(feedback.size(), 1);
        QFile broken(dir.filePath(u"broken.wav"_s));
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("no sound at all") > 0);
        broken.close();
        actions.keyDown(event({{u"path"_s, broken.fileName()}}));
        QTRY_COMPARE_WITH_TIMEOUT(feedback.size(), 2, 10000);
        QCOMPARE(actions.playing(), 0);
    }
};

QTEST_MAIN(TestSoundActions)
#include "tst_soundactions.moc"
