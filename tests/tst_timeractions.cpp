// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/imageloader.h"
#include "kde/timeractions.h"

#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestTimerActions : public QObject
{
    Q_OBJECT

    std::unique_ptr<TimerActions> actions;
    QMap<QString, QString> images;

    static ActionEvent event(int seconds, const QString &context = u"key"_s)
    {
        ActionEvent event;
        event.context = context;
        event.action = TimerActions::Timer;
        event.settings = {{u"seconds"_s, seconds}};
        event.title = u"Tea"_s;
        event.device = u"deck"_s;
        return event;
    }
    QString shown(const QString &context = u"key"_s) const
    {
        static const QRegularExpression text(u">([^<]*)</text>"_s);
        return text.match(images[context]).captured(1);
    }
    void tap(const ActionEvent &event)
    {
        actions->keyDown(event);
        actions->keyUp(event);
    }

private Q_SLOTS:
    void init()
    {
        images.clear();
        actions = std::make_unique<TimerActions>();
        connect(actions.get(), &ActionBackend::imageRequested, this, [this](const QString &context, const QString &image) {
            images[context] = image;
        });
    }

    void format()
    {
        QCOMPARE(TimerActions::format(0), u"0:00"_s);
        QCOMPARE(TimerActions::format(1), u"0:01"_s);
        QCOMPARE(TimerActions::format(245'000), u"4:05"_s);
        QCOMPARE(TimerActions::format(3'600'000), u"1:00:00"_s);
        QCOMPARE(TimerActions::format(86'399'000), u"23:59:59"_s);
    }

    void countsDown()
    {
        QSignalSpy finished(actions.get(), &TimerActions::finished);
        QSignalSpy feedback(actions.get(), &ActionBackend::feedbackRequested);
        actions->appear(event(2));
        QCOMPARE(shown(), u"0:02"_s);
        QVERIFY(!ImageLoader::load(images[u"key"_s], 96).isNull());
        tap(event(2));
        QTRY_COMPARE(shown(), u"0:01"_s);
        // Goes on while the key is on another page.
        actions->disappear(event(2));
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished.first(), (QVariantList{u"key"_s, u"Tea"_s, u"deck"_s}));
        QCOMPARE(feedback.size(), 1);
        actions->appear(event(2));
        QCOMPARE(shown(), u"0:00"_s);
        tap(event(2));
        QCOMPARE(shown(), u"0:02"_s);
    }

    void pausesAndStartsOver()
    {
        actions->appear(event(60));
        tap(event(60));
        QTRY_COMPARE(shown(), u"0:59"_s);
        tap(event(60));
        QTest::qWait(1300);
        QCOMPARE(shown(), u"0:59"_s);
        actions->keyDown(event(60)); // goes on, until it is held long enough
        QTRY_COMPARE(shown(), u"1:00"_s);
        actions->keyUp(event(60));
        QTest::qWait(300);
        QCOMPARE(shown(), u"1:00"_s);
        actions->settingsEdited(event(4000));
        QCOMPARE(shown(), u"1:06:40"_s);
    }
};

QTEST_MAIN(TestTimerActions)
#include "tst_timeractions.moc"
