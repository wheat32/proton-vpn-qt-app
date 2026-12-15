#include <QtTest/QtTest>
#include "rating/throughputMeter.h"

class TstThroughputMeter : public QObject
{
    Q_OBJECT

private slots:
    void add_insideTheWindow_isCounted()
    {
        ThroughputMeter meter;
        meter.add(1000, 100);
        meter.add(3999, 200);
        QCOMPARE(meter.countedBytes(), qint64(300));
    }

    void add_duringWarmUpOrAfterTheWindow_isLeftOut()
    {
        ThroughputMeter meter;
        meter.add(0, 1000);
        meter.add(999, 1000);
        meter.add(4000, 1000);
        meter.add(9000, 1000);
        QCOMPARE(meter.countedBytes(), qint64(0));
    }

    void mbps_isBitsOverTheWindow()
    {
        ThroughputMeter meter;
        // 75 MB in 3 s is 200 Mbps.
        meter.add(1500, 75000000);
        QCOMPARE(meter.mbps(), 200.0);
    }

    void mbps_nothingCounted_isZero()
    {
        QCOMPARE(ThroughputMeter().mbps(), 0.0);
    }

    void done_onlyOnceTheWindowIsOver()
    {
        const ThroughputMeter meter;
        QCOMPARE(meter.done(3999), false);
        QCOMPARE(meter.done(4000), true);
    }

    void customWindow_isUsed()
    {
        ThroughputMeter meter(0, 1000);
        meter.add(0, 125000);
        QCOMPARE(meter.mbps(), 1.0);
        QCOMPARE(meter.done(1000), true);
    }
};

QTEST_MAIN(TstThroughputMeter)
#include "tst_throughputMeter.moc"
