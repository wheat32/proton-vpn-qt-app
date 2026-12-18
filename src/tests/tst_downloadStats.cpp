#include <QtTest/QtTest>
#include "rating/downloadStats.h"

namespace
{
ServerList::Server makeServer(const QString& name, const QString& country, const QString& city,
                              const bool online = true, const int features = 0)
{
    ServerList::Server server;
    server.name = name;
    server.exitCountry = country;
    server.entryCountry = country;
    server.city = city;
    server.online = online;
    server.features = features;
    return server;
}

const QList<ServerList::Server> SERVERS = {
    makeServer(QStringLiteral("US-NY#2"), QStringLiteral("US"), QStringLiteral("New York")),
    makeServer(QStringLiteral("US-NY#1"), QStringLiteral("US"), QStringLiteral("New York")),
    makeServer(QStringLiteral("US-NY#3"), QStringLiteral("US"), QStringLiteral("New York"), false),
    makeServer(QStringLiteral("US-NJ#1"), QStringLiteral("US"), QStringLiteral("Secaucus")),
    makeServer(QStringLiteral("CH-US#1"), QStringLiteral("US"), QStringLiteral("New York"), true,
               ServerList::SecureCore),
    makeServer(QStringLiteral("DE#1"), QStringLiteral("DE"), QStringLiteral("Berlin")),
};
} // namespace

class TstDownloadStats : public QObject
{
    Q_OBJECT

private slots:
    void connectedThere_serverInTheCity_true()
    {
        QVERIFY(DownloadStats::connectedThere(SERVERS, QStringLiteral("US-NJ#1"), QStringLiteral("US"),
                                              QStringLiteral("Secaucus")));
        // As the CLI and the user may write them.
        QVERIFY(DownloadStats::connectedThere(SERVERS, QStringLiteral("us-nj#1"), QStringLiteral("us"),
                                              QStringLiteral("secaucus")));
    }

    void connectedThere_serverElsewhere_false()
    {
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("US-NJ#1"), QStringLiteral("US"),
                                               QStringLiteral("New York")), false);
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("DE#1"), QStringLiteral("US"),
                                               QStringLiteral("Berlin")), false);
    }

    void connectedThere_secureCore_false()
    {
        // It enters in Switzerland: its speed is not New York's.
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("CH-US#1"), QStringLiteral("US"),
                                               QStringLiteral("New York")), false);
    }

    void connectedThere_offlineUnknownOrNoCity_false()
    {
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("US-NY#3"), QStringLiteral("US"),
                                               QStringLiteral("New York")), false);
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("US-NY#9"), QStringLiteral("US"),
                                               QStringLiteral("New York")), false);
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QString(), QStringLiteral("US"),
                                               QStringLiteral("Secaucus")), false);
        // A country's test goes through every server: never just the current one.
        QCOMPARE(DownloadStats::connectedThere(SERVERS, QStringLiteral("US-NJ#1"), QStringLiteral("US"),
                                               QString()), false);
    }

    void median_oddAndEvenCounts()
    {
        QVERIFY(DownloadStats::median({}).has_value() == false);
        QCOMPARE(DownloadStats::median({180.0, 20.0, 90.0}).value(), 90.0);
        QCOMPARE(DownloadStats::median({100.0, 50.5}).value(), 75.25);
    }

    void targets_areOnlineServersButSecureCore_byName()
    {
        QStringList names;
        for (const ServerList::Server& server : DownloadStats::targets(SERVERS))
        {
            names << server.name;
        }
        QCOMPARE(names, (QStringList{QStringLiteral("DE#1"), QStringLiteral("US-NJ#1"), QStringLiteral("US-NY#1"),
                                     QStringLiteral("US-NY#2")}));
    }

    void medians_giveTheCityThenTheCountry()
    {
        const QHash<QString, double> byServer = {
            {QStringLiteral("US-NY#1"), 100.0},
            {QStringLiteral("US-NY#2"), 200.0},
            {QStringLiteral("US-NJ#1"), 30.0},
            {QStringLiteral("DE#1"), 999.0},
        };
        const QList<DownloadStats::LocationDownload> locations =
            DownloadStats::medians(SERVERS, byServer, QStringLiteral("us"), QStringLiteral("new york"));
        QCOMPARE(locations.size(), 2);
        QCOMPARE(locations.at(0).countryCode, QStringLiteral("US"));
        QCOMPARE(locations.at(0).city, QStringLiteral("new york"));
        QCOMPARE(locations.at(0).mbps, 150.0);
        QCOMPARE(locations.at(0).count, 2);
        QVERIFY(locations.at(0).server.isEmpty());
        // The other country's server is left out.
        QVERIFY(locations.at(1).city.isEmpty());
        QCOMPARE(locations.at(1).mbps, 100.0);
        QCOMPARE(locations.at(1).count, 3);
    }

    void medians_secureCoreAndUntestedServers_doNotCount()
    {
        const QHash<QString, double> byServer = {
            {QStringLiteral("US-NJ#1"), 30.0},
            {QStringLiteral("CH-US#1"), 500.0},
        };
        const QList<DownloadStats::LocationDownload> locations =
            DownloadStats::medians(SERVERS, byServer, QStringLiteral("US"), QStringLiteral("Secaucus"));
        QCOMPARE(locations.size(), 2);
        QCOMPARE(locations.at(1).mbps, 30.0);
        QCOMPARE(locations.at(1).count, 1);
        // A single result names its server.
        QCOMPARE(locations.at(1).server, QStringLiteral("US-NJ#1"));
    }

    void medians_offlineServersResultsStillCount()
    {
        const QList<DownloadStats::LocationDownload> locations = DownloadStats::medians(
            SERVERS, {{QStringLiteral("US-NY#3"), 42.0}}, QStringLiteral("US"), QStringLiteral("New York"));
        QCOMPARE(locations.size(), 2);
        QCOMPARE(locations.at(0).mbps, 42.0);
    }

    void medians_noResults_isEmpty()
    {
        QVERIFY(DownloadStats::medians(SERVERS, {}, QStringLiteral("US"), QStringLiteral("New York")).isEmpty());
        // An empty city gives the country alone.
        const QList<DownloadStats::LocationDownload> country =
            DownloadStats::medians(SERVERS, {{QStringLiteral("DE#1"), 80.0}}, QStringLiteral("DE"), QString());
        QCOMPARE(country.size(), 1);
        QVERIFY(country.at(0).city.isEmpty());
    }
};

QTEST_MAIN(TstDownloadStats)
#include "tst_downloadStats.moc"
