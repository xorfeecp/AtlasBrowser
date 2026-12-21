#include "perf/PerfPolicy.h"
#include <QtTest>

using namespace sb::PerfPolicy;

class TstPerfPolicy : public QObject {
    Q_OBJECT
private slots:
    void tiersFromHardware() {
        QCOMPARE(thresholdsFor({4096, 4}).tier, QString("constrained"));
        QCOMPARE(thresholdsFor({8192, 4}).tier, QString("standard"));
        QCOMPARE(thresholdsFor({16384, 8}).tier, QString("comfortable"));
        QCOMPARE(thresholdsFor({32768, 16}).tier, QString("ample"));
        QVERIFY(thresholdsFor({4096, 2}).cpuWarn < thresholdsFor({4096, 8}).cpuWarn);
        QVERIFY(thresholdsFor({4096, 4}).maxAwakeTabs < thresholdsFor({16384, 4}).maxAwakeTabs);
    }
    void calmMachineDoesNothing() {
        const auto t = thresholdsFor({8192, 4});
        Sample s{8192, 5000, 150, 900, 8.0, 30, 4, 6, false};
        const auto d = evaluate(t, s);
        QVERIFY(!d.pressure);
        QVERIFY(d.minor.isEmpty());
        QVERIFY(d.recommend.isEmpty());
    }
    void memoryPressureRecommendsSleepAndLean() {
        const auto t = thresholdsFor({4096, 4});
        Sample s{4096, 300, 180, 1500, 20.0, 40, 9, 14, false};
        const auto d = evaluate(t, s);
        QVERIFY(d.pressure);
        QVERIFY(d.recommend.contains(Recommendation::SleepInactiveTabs));
        QVERIFY(d.recommend.contains(Recommendation::EnableLean));
        QVERIFY(d.minor.contains(Minor::TrimInterfaceCaches));
        QVERIFY(!d.reason.isEmpty());
    }
    void leanAlreadyOnIsNotRecommendedAgain() {
        const auto t = thresholdsFor({4096, 4});
        Sample s{4096, 300, 180, 1500, 20.0, 40, 9, 14, true};
        QVERIFY(!evaluate(t, s).recommend.contains(Recommendation::EnableLean));
    }
    void recommendationsNeedSustainedPressureAndRespectLater() {
        Evaluator ev(thresholdsFor({8192, 4}), 3, 5);
        Sample busy{8192, 4000, 200, 1000, 95.0, 400, 5, 8, false};
        QVERIFY(ev.feed(busy).recommend.isEmpty());
        QVERIFY(ev.feed(busy).recommend.isEmpty());
        QVERIFY(!ev.feed(busy).recommend.isEmpty());           // third sample in a row
        ev.snooze();                                           // "Later"
        for (int i = 0; i < 4; ++i) QVERIFY(ev.feed(busy).recommend.isEmpty());
        ev.feed(busy);
        ev.feed(busy);
        QVERIFY(!ev.feed(busy).recommend.isEmpty());           // after the cool-down
    }
    void minorActionsAreAutomatic() {
        const auto t = thresholdsFor({8192, 4});
        Sample laggy{8192, 5000, 150, 900, 10.0, 600, 3, 4, false};
        const auto d = evaluate(t, laggy);
        QVERIFY(d.minor.contains(Minor::ReduceMotion));
        QVERIFY(d.minor.contains(Minor::DeferBackgroundWork));
    }
};

QTEST_GUILESS_MAIN(TstPerfPolicy)
#include "tst_perfpolicy.moc"
