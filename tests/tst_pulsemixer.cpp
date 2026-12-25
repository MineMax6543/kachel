// SPDX-License-Identifier: GPL-3.0-or-later
// Changes volumes, so it only runs inside soundserver.sh.
#include "kde/pulsemixer.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPulseMixer : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        const QString dir = qEnvironmentVariable("KACHEL_SOUND_SERVER");
        if (dir.isEmpty() || !qEnvironmentVariable("PULSE_SERVER").startsWith("unix:"_L1 + dir)) {
            QSKIP("Not started by soundserver.sh");
        }
    }

    void levels_data()
    {
        QTest::addColumn<QString>("target");
        QTest::newRow("speakers") << QString(AudioMixer::Output);
        QTest::newRow("microphone") << QString(AudioMixer::Input);
        QTest::newRow("app") << u"Music"_s;
    }

    void levels()
    {
        QFETCH(const QString, target);
        PulseMixer mixer;
        QVERIFY(!mixer.level(target));
        mixer.start();
        QTRY_VERIFY(mixer.level(target));
        QCOMPARE(mixer.level(target)->percent, 100);
        QVERIFY(!mixer.level(target)->muted);
        QTRY_COMPARE(mixer.apps(), QStringList{u"Music"_s});

        QSignalSpy changed(&mixer, &AudioMixer::changed);
        mixer.setVolume(target, 37);
        QTRY_COMPARE(mixer.level(target)->percent, 37);
        QVERIFY(!changed.isEmpty());
        mixer.setMuted(target, true);
        QTRY_VERIFY(mixer.level(target)->muted);
        mixer.setMuted(target, false);
        QTRY_VERIFY(!mixer.level(target)->muted);
        QCOMPARE(mixer.level(target)->percent, 37);

        // The others stay as they are.
        PulseMixer second;
        second.start();
        QTRY_VERIFY(second.level(target));
        QTRY_COMPARE(second.level(target)->percent, 37);
        mixer.setVolume(target, 100);
        QTRY_COMPARE(second.level(target)->percent, 100);
        QVERIFY(!mixer.level(u"Nobody"_s));
        mixer.setVolume(u"Nobody"_s, 10);
    }
};

QTEST_GUILESS_MAIN(TestPulseMixer)

#include "tst_pulsemixer.moc"
