#include <QtTest/QtTest>
#include "pages/locationCatalog.h"

namespace
{
using LocationCatalog::City;
using LocationCatalog::Country;
using LocationCatalog::Filters;
using LocationCatalog::Listed;

City city(const QString& name, const QString& features = QString(), const std::optional<double> latency = std::nullopt)
{
    return {.name = name, .title = name, .features = features, .latency = latency, .download = std::nullopt};
}

// Germany (two cities), Switzerland (Zürich), the United States (the user's,
// two cities) and Japan, whose cities are not in yet.
QList<Country> sampleCountries()
{
    return {
        {.code = QStringLiteral("DE"), .name = QStringLiteral("Germany"), .local = false, .citiesKnown = true,
         .cities = {city(QStringLiteral("Berlin"), QStringLiteral("P2P"), 40.0),
                    city(QStringLiteral("Frankfurt"), QStringLiteral("P2P, Secure Core, Tor"), 30.0)},
         .latency = 35.0, .download = std::nullopt},
        {.code = QStringLiteral("CH"), .name = QStringLiteral("Switzerland"), .local = false, .citiesKnown = true,
         .cities = {city(QStringLiteral("Zürich"), QStringLiteral("Secure Core"))},
         .latency = std::nullopt, .download = std::nullopt},
        {.code = QStringLiteral("US"), .name = QStringLiteral("United States"), .local = true, .citiesKnown = true,
         .cities = {city(QStringLiteral("New York"), QString(), 20.0), city(QStringLiteral("Chicago"), QString(), 25.0)},
         .latency = 22.0, .download = std::nullopt},
        {.code = QStringLiteral("JP"), .name = QStringLiteral("Japan"), .local = false, .citiesKnown = false,
         .cities = {}, .latency = 150.0, .download = std::nullopt},
    };
}

bool noFavorites(const QString&, const QString&)
{
    return false;
}

// The listed countries' codes, in order.
QStringList codes(const QList<Country>& countries, const QList<Listed>& listed)
{
    QStringList result;
    for (const Listed& entry : listed)
    {
        result << countries.at(entry.country).code;
    }
    return result;
}

// One listed country's cities, by name, in order.
QStringList cityNames(const QList<Country>& countries, const QList<Listed>& listed, const QString& code)
{
    QStringList result;
    for (const Listed& entry : listed)
    {
        if (countries.at(entry.country).code != code) continue;
        for (const int index : entry.cities)
        {
            result << countries.at(entry.country).cities.at(index).name;
        }
    }
    return result;
}

const Listed* find(const QList<Country>& countries, const QList<Listed>& listed, const QString& code)
{
    for (const Listed& entry : listed)
    {
        if (countries.at(entry.country).code == code)
        {
            return &entry;
        }
    }
    return nullptr;
}
} // namespace

class TstLocationCatalog : public QObject
{
    Q_OBJECT

private slots:
    void folded_dropsCaseAndAccents()
    {
        QCOMPARE(LocationCatalog::folded(QStringLiteral("Zürich")), QStringLiteral("zurich"));
        QCOMPARE(LocationCatalog::folded(QStringLiteral("São Paulo")), QStringLiteral("sao paulo"));
        QCOMPARE(LocationCatalog::folded(QStringLiteral("Côte d'Ivoire")), QStringLiteral("cote d'ivoire"));
    }

    void list_noSearch_everyCountryByNameWithTheUsersFirst()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, Filters(), noFavorites, LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"US", "DE", "JP", "CH"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("US")), QStringList({"Chicago", "New York"}));
        QCOMPARE(find(countries, listed, QStringLiteral("DE"))->foundByCity, false);
    }

    void list_searchByCountryName_showsAllItsCities()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, {.search = QStringLiteral(" germ ")},
                                                           noFavorites, LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"DE"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Berlin", "Frankfurt"}));
        QCOMPARE(listed.first().foundByCity, false);
    }

    void list_searchByCountryCode_findsTheCountryOnly()
    {
        const QList<Country> countries = sampleCountries();
        QCOMPARE(codes(countries, LocationCatalog::list(countries, {.search = QStringLiteral("de")}, noFavorites,
                                                        LocationSort::Key::Name, Qt::AscendingOrder)),
                 QStringList({"DE"}));
        QCOMPARE(codes(countries, LocationCatalog::list(countries, {.search = QStringLiteral("us")}, noFavorites,
                                                        LocationSort::Key::Name, Qt::AscendingOrder)),
                 QStringList({"US"}));
    }

    void list_searchByCity_showsThatCityAndOpensTheCountry()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, {.search = QStringLiteral("frank")},
                                                           noFavorites, LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"DE"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Frankfurt"}));
        QCOMPARE(listed.first().foundByCity, true);
    }

    void list_searchWithoutAccents_findsAccentedCity()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, {.search = QStringLiteral("ZURICH")},
                                                           noFavorites, LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"CH"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("CH")), QStringList({QStringLiteral("Zürich")}));
    }

    void list_searchMatchingNothing_listsNothing()
    {
        QVERIFY(LocationCatalog::list(sampleCountries(), {.search = QStringLiteral("atlantis")}, noFavorites,
                                      LocationSort::Key::Name, Qt::AscendingOrder)
                    .isEmpty());
    }

    void list_featureFilter_keepsMatchingCitiesAndUnknownCountries()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, {.p2p = true}, noFavorites,
                                                           LocationSort::Key::Name, Qt::AscendingOrder);
        // Japan's cities are not in yet, so it may have P2P servers.
        QCOMPARE(codes(countries, listed), QStringList({"DE", "JP"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Berlin", "Frankfurt"}));

        const QList<Listed> both = LocationCatalog::list(countries, {.p2p = true, .tor = true}, noFavorites,
                                                         LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(cityNames(countries, both, QStringLiteral("DE")), QStringList({"Frankfurt"}));
    }

    void list_favoritesOnly_listsFavoritesAndTheirCountries()
    {
        const QList<Country> countries = sampleCountries();
        const auto isFavorite = [](const QString& code, const QString& city)
        {
            return (code == QStringLiteral("DE") && city == QStringLiteral("Berlin"))
                || (code == QStringLiteral("JP") && city.isEmpty() == true);
        };
        const QList<Listed> listed = LocationCatalog::list(countries, {.favoritesOnly = true}, isFavorite,
                                                           LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"DE", "JP"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Berlin"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("JP")), QStringList());
    }

    void list_byLatency_lowestFirstAndUnmeasuredLast()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, Filters(), noFavorites,
                                                           LocationSort::Key::Latency, Qt::AscendingOrder);
        // The user's country is not put first: the order is the measurements'.
        QCOMPARE(codes(countries, listed), QStringList({"US", "DE", "JP", "CH"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Frankfurt", "Berlin"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("US")), QStringList({"New York", "Chicago"}));
    }

    void list_byNameFromZ_doesNotPutTheUsersFirst()
    {
        const QList<Country> countries = sampleCountries();
        const QList<Listed> listed = LocationCatalog::list(countries, Filters(), noFavorites, LocationSort::Key::Name,
                                                           Qt::DescendingOrder);
        QCOMPARE(codes(countries, listed), QStringList({"US", "CH", "JP", "DE"}));
        QCOMPARE(cityNames(countries, listed, QStringLiteral("DE")), QStringList({"Frankfurt", "Berlin"}));
    }

    void citiesFromServers_groupsByCountryWithTheFilteredFeatures()
    {
        QList<ServerList::Server> servers;
        servers << ServerList::Server{.name = QStringLiteral("DE#1"), .exitCountry = QStringLiteral("de"),
                                      .city = QStringLiteral("Frankfurt"), .features = ServerList::P2P};
        servers << ServerList::Server{.name = QStringLiteral("DE#2"), .exitCountry = QStringLiteral("DE"),
                                      .city = QStringLiteral("Frankfurt"),
                                      .features = ServerList::Tor | ServerList::Streaming};
        servers << ServerList::Server{.name = QStringLiteral("CH-DE#1"), .exitCountry = QStringLiteral("DE"),
                                      .city = QStringLiteral("Berlin"), .features = ServerList::SecureCore};
        servers << ServerList::Server{.name = QStringLiteral("NL#1"), .exitCountry = QStringLiteral("NL"),
                                      .city = QStringLiteral("Amsterdam")};
        servers << ServerList::Server{.name = QStringLiteral("XX#1"), .exitCountry = QStringLiteral("NL"),
                                      .city = QString()};

        const QMap<QString, LocationCatalog::CityList> cities = LocationCatalog::citiesFromServers(servers);
        QCOMPARE(cities.keys(), QStringList({"DE", "NL"}));
        const LocationCatalog::CityList expectedGermany = {
            {QStringLiteral("Berlin"), QStringLiteral("Secure Core")},
            {QStringLiteral("Frankfurt"), QStringLiteral("P2P, Tor")},
        };
        QCOMPARE(cities.value(QStringLiteral("DE")), expectedGermany);
        const LocationCatalog::CityList expectedNetherlands = {{QStringLiteral("Amsterdam"), QString()}};
        QCOMPARE(cities.value(QStringLiteral("NL")), expectedNetherlands);
    }
};

QTEST_MAIN(TstLocationCatalog)
#include "tst_locationCatalog.moc"
