#include <QtTest/QtTest>
#include "rating/probeSettings.h"
#include "rating/ratingFormat.h"

namespace
{
const QLocale US(QLocale::English, QLocale::UnitedStates);
} // namespace

// The text of the results, and the settings a measurement is run with.
class TstRatingFormat : public QObject
{
    Q_OBJECT

private slots:
    void latency_isWholeMilliseconds()
    {
        QCOMPARE(RatingFormat::latency(44.4, US), QStringLiteral("44 ms"));
        QCOMPARE(RatingFormat::latency(44.5, US), QStringLiteral("45 ms"));
        QCOMPARE(RatingFormat::latency(1234, US), QStringLiteral("1,234 ms"));
    }

    void download_fastIsWholeAndSlowHasADecimal()
    {
        QCOMPARE(RatingFormat::download(184.2, US), QStringLiteral("184 Mbps"));
        QCOMPARE(RatingFormat::download(10.0, US), QStringLiteral("10 Mbps"));
        QCOMPARE(RatingFormat::download(8.44, US), QStringLiteral("8.4 Mbps"));
        QCOMPARE(RatingFormat::download(1234.0, US), QStringLiteral("1,234 Mbps"));
    }

    void roughDuration_minutesUnderTwoHoursThenHours()
    {
        QCOMPARE(RatingFormat::roughDuration(30), QStringLiteral("less than a minute"));
        QCOMPARE(RatingFormat::roughDuration(60), QStringLiteral("about 1 minute"));
        QCOMPARE(RatingFormat::roughDuration(89), QStringLiteral("about 1 minute"));
        QCOMPARE(RatingFormat::roughDuration(36 * 8), QStringLiteral("about 5 minutes"));
        QCOMPARE(RatingFormat::roughDuration(704 * 8), QStringLiteral("about 94 minutes"));
        QCOMPARE(RatingFormat::roughDuration(2 * 60 * 60), QStringLiteral("about 2 hours"));
        QCOMPARE(RatingFormat::roughDuration(5988 * 8), QStringLiteral("about 13 hours"));
    }

    void none_isALoneDash()
    {
        QCOMPARE(RatingFormat::none().size(), 1);
    }

    void probeSettings_balancedIsTheAgreed128()
    {
        const ProbeSettings balanced = ProbeSettings::forSpeed(AppConfig::MeasurementSpeed::Balanced);
        QCOMPARE(balanced.concurrency, 128);
        QCOMPARE(balanced.tries, 3);
        QCOMPARE(balanced.timeoutMs, 1000);
    }

    void probeSettings_fastIsWiderAndThoroughNarrowerWithMoreTries()
    {
        const ProbeSettings fast = ProbeSettings::forSpeed(AppConfig::MeasurementSpeed::Fast);
        const ProbeSettings balanced = ProbeSettings::forSpeed(AppConfig::MeasurementSpeed::Balanced);
        const ProbeSettings thorough = ProbeSettings::forSpeed(AppConfig::MeasurementSpeed::Thorough);
        QVERIFY(fast.concurrency > balanced.concurrency);
        QVERIFY(thorough.concurrency < balanced.concurrency);
        QVERIFY(thorough.tries > balanced.tries);
        QCOMPARE(fast.timeoutMs, balanced.timeoutMs);
        QCOMPARE(thorough.timeoutMs, balanced.timeoutMs);
    }
};

QTEST_MAIN(TstRatingFormat)
#include "tst_ratingFormat.moc"
