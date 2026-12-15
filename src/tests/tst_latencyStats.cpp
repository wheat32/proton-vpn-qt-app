#include <QtTest/QtTest>
#include "rating/latencyStats.h"

namespace
{
ServerList::Server makeServer(const QString& name, const QString& country, const QString& city,
                              const QStringList& entryIps, const bool online = true, const int features = 0)
{
    ServerList::Server server;
    server.name = name;
    server.exitCountry = country;
    server.entryCountry = country;
    server.city = city;
    server.entryIps = entryIps;
    server.online = online;
    server.features = features;
    return server;
}
} // namespace

class TstLatencyStats : public QObject
{
    Q_OBJECT

private slots:
    void median_noSamples_isNone()
    {
        QVERIFY(LatencyStats::median({}).has_value() == false);
    }

    void median_oddCount_isTheMiddleOne()
    {
        QCOMPARE(LatencyStats::median({50, 10, 30}).value(), 30);
        QCOMPARE(LatencyStats::median({7}).value(), 7);
    }

    void median_evenCount_isTheRoundedMeanOfTheMiddleTwo()
    {
        QCOMPARE(LatencyStats::median({13, 10}).value(), 12);
        QCOMPARE(LatencyStats::median({40, 10, 20, 30}).value(), 25);
    }

    void runUsable_halfLostOrLess_isKept()
    {
        QCOMPARE(LatencyStats::runUsable(10, 0), true);
        QCOMPARE(LatencyStats::runUsable(10, 5), true);
    }

    void runUsable_mostLostOrNoTries_isDropped()
    {
        QCOMPARE(LatencyStats::runUsable(10, 6), false);
        QCOMPARE(LatencyStats::runUsable(0, 0), false);
    }

    void serverLatency_isTheMedianOfItsAnsweredAddresses()
    {
        const QHash<QString, int> byAddress{{QStringLiteral("a"), 40}, {QStringLiteral("b"), 60},
                                            {QStringLiteral("c"), 90}};
        const ServerList::Server server = makeServer(QStringLiteral("US-NY#1"), QStringLiteral("US"),
                                                     QStringLiteral("New York"),
                                                     {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("x")});
        QCOMPARE(LatencyStats::serverLatency(server, byAddress).value(), 50);
    }

    void serverLatency_noAddressAnswered_isNone()
    {
        const ServerList::Server server = makeServer(QStringLiteral("US-NY#1"), QStringLiteral("US"),
                                                     QStringLiteral("New York"), {QStringLiteral("x")});
        QVERIFY(LatencyStats::serverLatency(server, {}).has_value() == false);
    }

    void countsForLocation_onlyOnlineServersWithoutSecureCore()
    {
        const QStringList ips{QStringLiteral("a")};
        QCOMPARE(LatencyStats::countsForLocation(makeServer(QStringLiteral("A"), QStringLiteral("US"), QString(), ips)),
                 true);
        QCOMPARE(LatencyStats::countsForLocation(
                     makeServer(QStringLiteral("B"), QStringLiteral("US"), QString(), ips, false)), false);
        QCOMPARE(LatencyStats::countsForLocation(makeServer(QStringLiteral("C"), QStringLiteral("US"), QString(), ips,
                                                            true, ServerList::SecureCore)), false);
        QCOMPARE(LatencyStats::countsForLocation(makeServer(QStringLiteral("D"), QStringLiteral("US"), QString(), ips,
                                                            true, ServerList::P2P | ServerList::Tor)), true);
    }

    void byLocation_wholeCountries_givesEachCityAndCountry()
    {
        const QHash<QString, int> byAddress{{QStringLiteral("ny1"), 40}, {QStringLiteral("ny2"), 50},
                                            {QStringLiteral("nj"), 30},  {QStringLiteral("sc"), 200},
                                            {QStringLiteral("off"), 1},  {QStringLiteral("de"), 100}};
        const QList<ServerList::Server> servers{
            makeServer(QStringLiteral("US-NY#1"), QStringLiteral("us"), QStringLiteral("New York"), {QStringLiteral("ny1")}),
            makeServer(QStringLiteral("US-NY#2"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("ny2")}),
            makeServer(QStringLiteral("US-NJ#1"), QStringLiteral("US"), QStringLiteral("Secaucus"), {QStringLiteral("nj")}),
            makeServer(QStringLiteral("CH-US#1"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("sc")},
                       true, ServerList::SecureCore),
            makeServer(QStringLiteral("US-NY#3"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("off")},
                       false),
            makeServer(QStringLiteral("US-NY#4"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("none")}),
            makeServer(QStringLiteral("DE-BE#1"), QStringLiteral("DE"), QStringLiteral("Berlin"), {QStringLiteral("de")}),
        };

        const QList<LatencyStats::LocationLatency> locations = LatencyStats::byLocation(servers, byAddress, true);
        QCOMPARE(locations.size(), 5);
        const QList<std::tuple<QString, QString, int>> expected{
            {QStringLiteral("DE"), QString(), 100},
            {QStringLiteral("DE"), QStringLiteral("Berlin"), 100},
            {QStringLiteral("US"), QString(), 40},
            {QStringLiteral("US"), QStringLiteral("New York"), 45},
            {QStringLiteral("US"), QStringLiteral("Secaucus"), 30},
        };
        for (qsizetype i = 0; i < expected.size(); ++i)
        {
            QCOMPARE(locations.at(i).countryCode, std::get<0>(expected.at(i)));
            QCOMPARE(locations.at(i).city, std::get<1>(expected.at(i)));
            QCOMPARE(locations.at(i).ms, std::get<2>(expected.at(i)));
        }
    }

    void byLocation_citiesOnly_leavesTheCountryOut()
    {
        const QHash<QString, int> byAddress{{QStringLiteral("a"), 40}};
        const QList<ServerList::Server> servers{
            makeServer(QStringLiteral("US-NY#1"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("a")}),
        };
        const QList<LatencyStats::LocationLatency> locations = LatencyStats::byLocation(servers, byAddress, false);
        QCOMPARE(locations.size(), 1);
        QCOMPARE(locations.first().city, QStringLiteral("New York"));
        QCOMPARE(locations.first().ms, 40);
    }

    void byLocation_nothingAnswered_isEmpty()
    {
        const QList<ServerList::Server> servers{
            makeServer(QStringLiteral("US-NY#1"), QStringLiteral("US"), QStringLiteral("New York"), {QStringLiteral("a")}),
        };
        QVERIFY(LatencyStats::byLocation(servers, {}, true).isEmpty());
    }
};

QTEST_MAIN(TstLatencyStats)
#include "tst_latencyStats.moc"
