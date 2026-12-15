#include <QtTest/QtTest>
#include <QFile>
#include <QStandardPaths>
#include "appConfig.h"
#include "rating/ratingStore.h"

namespace
{
QString storeFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/ProtonVPN-Qt/measurements.json");
}

// Over the day RatingStore keeps results for.
constexpr qint64 MINUTE_S = 60;
constexpr qint64 HOUR_S = 60 * MINUTE_S;
constexpr qint64 OLDER_THAN_A_DAY_S = RatingStore::MAX_AGE_SECONDS + MINUTE_S;

// The United States' download speed, as one test's median.
QList<DownloadStats::LocationDownload> usMedian(const double mbps)
{
    return {{.countryCode = QStringLiteral("US"), .city = QString(), .mbps = mbps, .count = 1,
             .server = QStringLiteral("US#1")}};
}
} // namespace

class TstRatingStore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QFile::remove(storeFile());
        QVERIFY(RatingStore::instance().isEmpty());
    }

    void cleanupTestCase()
    {
        QStandardPaths::setTestModeEnabled(false);
    }

    void cleanup()
    {
        RatingStore::instance().setForgetOld(true);
        RatingStore::instance().clear();
    }

    void recordLatency_isReadBackByLocationAndAddress()
    {
        RatingStore& store = RatingStore::instance();
        store.recordLatency({{QStringLiteral("1.2.3.4"), 44}},
                            {{.countryCode = QStringLiteral("US"), .city = QStringLiteral("New York"), .ms = 44},
                             {.countryCode = QStringLiteral("US"), .city = QString(), .ms = 50}},
                            QDateTime::currentDateTimeUtc());
        QCOMPARE(store.latencyAt(QStringLiteral("US"), QStringLiteral("New York"))->value, 44.0);
        // Either case finds it.
        QCOMPARE(store.latencyAt(QStringLiteral("us"), QStringLiteral("new york"))->value, 44.0);
        QCOMPARE(store.latencyAt(QStringLiteral("US"), QString())->value, 50.0);
        QVERIFY(store.latencyAt(QStringLiteral("US"), QStringLiteral("Chicago")).has_value() == false);
        QCOMPARE(store.addressLatencies().value(QStringLiteral("1.2.3.4")), 44);
    }

    void latencyOfAddress_givesTheValueAndWhenItWasMeasured()
    {
        RatingStore& store = RatingStore::instance();
        const QDateTime measuredAt = QDateTime::currentDateTimeUtc().addSecs(-MINUTE_S);
        store.recordLatency({{QStringLiteral("5.6.7.8"), 31}}, {}, measuredAt);
        const std::optional<RatingStore::Reading> reading = store.latencyOfAddress(QStringLiteral("5.6.7.8"));
        QVERIFY(reading.has_value() == true);
        QCOMPARE(reading->value, 31.0);
        QCOMPARE(reading->measuredAt.toSecsSinceEpoch(), measuredAt.toSecsSinceEpoch());
        QVERIFY(store.latencyOfAddress(QStringLiteral("9.9.9.9")).has_value() == false);
    }

    void recordLatency_replacesThoseMeasuredAndKeepsTheRest()
    {
        RatingStore& store = RatingStore::instance();
        const QDateTime now = QDateTime::currentDateTimeUtc();
        store.recordLatency({{QStringLiteral("a"), 10}, {QStringLiteral("b"), 20}}, {}, now);
        store.recordLatency({{QStringLiteral("a"), 30}}, {}, now);
        QCOMPARE(store.addressLatencies().value(QStringLiteral("a")), 30);
        QCOMPARE(store.addressLatencies().value(QStringLiteral("b")), 20);
    }

    void recordDownload_keepsTheServerAndItsLocationsMedians()
    {
        RatingStore& store = RatingStore::instance();
        store.recordDownload(QStringLiteral("US-NJ#203"), 184.5,
                             {{.countryCode = QStringLiteral("US"), .city = QStringLiteral("Secaucus"), .mbps = 184.5,
                               .count = 1, .server = QStringLiteral("US-NJ#203")},
                              {.countryCode = QStringLiteral("US"), .city = QString(), .mbps = 120.0, .count = 7,
                               .server = QString()}},
                             QDateTime::currentDateTimeUtc());
        const std::optional<RatingStore::Reading> city = store.downloadAt(QStringLiteral("US"),
                                                                          QStringLiteral("Secaucus"));
        QVERIFY(city.has_value());
        QCOMPARE(city->value, 184.5);
        QCOMPARE(city->server, QStringLiteral("US-NJ#203"));
        QCOMPARE(city->count, 1);
        const std::optional<RatingStore::Reading> country = store.downloadAt(QStringLiteral("US"), QString());
        QCOMPARE(country->value, 120.0);
        QCOMPARE(country->count, 7);
        QVERIFY(country->server.isEmpty());
        QCOMPARE(store.downloadOfServer(QStringLiteral("US-NJ#203"))->value, 184.5);
        QCOMPARE(store.serverDownloads().value(QStringLiteral("US-NJ#203")), 184.5);
    }

    void results_areSavedAndReadBack()
    {
        RatingStore& store = RatingStore::instance();
        const QDateTime measuredAt = QDateTime::currentDateTimeUtc().addSecs(-60);
        store.recordLatency({{QStringLiteral("1.2.3.4"), 44}},
                            {{.countryCode = QStringLiteral("DE"), .city = QStringLiteral("Berlin"), .ms = 101}},
                            measuredAt);
        store.recordDownload(QStringLiteral("DE#1"), 99.0,
                             {{.countryCode = QStringLiteral("DE"), .city = QString(), .mbps = 99.0, .count = 3,
                               .server = QStringLiteral("DE#1")}},
                             measuredAt);
        store.reload();
        QCOMPARE(store.latencyAt(QStringLiteral("DE"), QStringLiteral("Berlin"))->value, 101.0);
        QCOMPARE(store.addressLatencies().value(QStringLiteral("1.2.3.4")), 44);
        const std::optional<RatingStore::Reading> download = store.downloadAt(QStringLiteral("DE"), QString());
        QCOMPARE(download->server, QStringLiteral("DE#1"));
        QCOMPARE(download->count, 3);
        QCOMPARE(store.downloadOfServer(QStringLiteral("DE#1"))->value, 99.0);
        // To the second, as the file keeps it.
        QCOMPARE(download->measuredAt.toSecsSinceEpoch(), measuredAt.toSecsSinceEpoch());
    }

    void recording_emitsChanged()
    {
        QSignalSpy changed(&RatingStore::instance(), &RatingStore::changed);
        RatingStore::instance().recordDownload(QStringLiteral("US#1"), 50.0, usMedian(50.0),
                                               QDateTime::currentDateTimeUtc());
        QCOMPARE(changed.count(), 1);
    }

    void oldResults_withForgettingOn_areHiddenThenDropped()
    {
        RatingStore& store = RatingStore::instance();
        const QDateTime now = QDateTime::currentDateTimeUtc();
        store.recordLatency({{QStringLiteral("a"), 10}},
                            {{.countryCode = QStringLiteral("US"), .city = QString(), .ms = 10}},
                            now.addSecs(-OLDER_THAN_A_DAY_S));
        QVERIFY(store.latencyAt(QStringLiteral("US"), QString()).has_value() == false);
        QVERIFY(store.addressLatencies().isEmpty());
        QVERIFY(store.latencyOfAddress(QStringLiteral("a")).has_value() == false);
        QCOMPARE(store.isEmpty(), false);

        store.forgetOld(now);
        QCOMPARE(store.isEmpty(), true);
    }

    void oldResults_withForgettingOff_areKeptUntilItIsOn()
    {
        RatingStore& store = RatingStore::instance();
        store.setForgetOld(false);
        const QDateTime now = QDateTime::currentDateTimeUtc();
        store.recordDownload(QStringLiteral("US#1"), 50.0, usMedian(50.0), now.addSecs(-OLDER_THAN_A_DAY_S));
        store.forgetOld(now);
        QCOMPARE(store.downloadAt(QStringLiteral("US"), QString())->value, 50.0);

        store.setForgetOld(true);
        QCOMPARE(store.isEmpty(), true);
    }

    void recentResults_areKept()
    {
        RatingStore& store = RatingStore::instance();
        const QDateTime now = QDateTime::currentDateTimeUtc();
        store.recordDownload(QStringLiteral("US#1"), 50.0, usMedian(50.0), now.addSecs(-HOUR_S));
        store.forgetOld(now);
        QCOMPARE(store.downloadAt(QStringLiteral("US"), QString())->value, 50.0);
    }

    void clear_removesEverythingAndSavesThat()
    {
        RatingStore& store = RatingStore::instance();
        store.recordDownload(QStringLiteral("US#1"), 50.0, usMedian(50.0), QDateTime::currentDateTimeUtc());
        store.clear();
        QCOMPARE(store.isEmpty(), true);
        store.reload();
        QCOMPARE(store.isEmpty(), true);
    }

    void fileOfAnotherVersion_isIgnored()
    {
        QFile file(storeFile());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"version": 99, "download_by_location": {"US|": {"value": 1, "measured_at": "2026-12-14T00:00:00Z"}}})");
        file.close();
        RatingStore::instance().reload();
        QCOMPARE(RatingStore::instance().isEmpty(), true);
    }
};

QTEST_MAIN(TstRatingStore)
#include "tst_ratingStore.moc"
