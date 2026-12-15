#pragma once

// locationCatalog.h
// What the Countries page lists: each country with its cities, narrowed by
// the search and the filters, in the order chosen. The page supplies the
// names, features and measurements; the rules here need nothing else, so
// they are unit tested.

#include "../cli/serverFilters.h"
#include "../cli/serverList.h"
#include "../rating/locationSort.h"

#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <algorithm>
#include <functional>
#include <optional>

namespace LocationCatalog
{
// A country's cities as `protonvpn cities list` gives them: (city, features),
// the features as it prints them ("P2P, Secure Core").
using CityList = QList<QPair<QString, QString>>;

struct City
{
    QString name;      // as the CLI names it, which is what connecting takes
    QString title;     // as shown: with its region where the name needs one
    QString features;
    std::optional<double> latency;   // ms
    std::optional<double> download;  // Mbps
};

struct Country
{
    QString code;
    QString name;
    // The country the user is in: listed first when sorted by name.
    bool local = false;
    // False until its cities are in; the filters then let it through.
    bool citiesKnown = false;
    QList<City> cities;
    std::optional<double> latency;
    std::optional<double> download;
};

struct Filters
{
    QString search;
    bool p2p = false;
    bool secureCore = false;
    bool tor = false;
    bool favoritesOnly = false;
};

// A country as listed: the cities shown under it, in order, and whether the
// search found it by them, so that it opens to show them.
struct Listed
{
    int country = 0;      // in the countries given
    QList<int> cities;    // in its cities
    bool foundByCity = false;
};

// Whether a location is a favorite; an empty city is the country's fastest server.
using IsFavorite = std::function<bool(const QString& countryCode, const QString& city)>;

namespace Detail
{
// The features the filters go by, as the CLI names them: the order it prints them in.
inline const QList<QPair<int, QString>>& filterFeatureNames()
{
    static const QList<QPair<int, QString>> names = {
        {ServerList::P2P, QStringLiteral("P2P")},
        {ServerList::SecureCore, QStringLiteral("Secure Core")},
        {ServerList::Tor, QStringLiteral("Tor")},
    };
    return names;
}

inline QList<int> sortedIndices(const QList<LocationSort::Row>& rows, const LocationSort::Key key,
                                const Qt::SortOrder order)
{
    QList<LocationSort::Row> sorted = rows;
    LocationSort::sort(sorted, key, order);
    QList<int> indices;
    indices.reserve(sorted.size());
    for (const LocationSort::Row& row : sorted)
    {
        indices.append(row.index);
    }
    return indices;
}
} // namespace Detail

// Lower case without accents, so that a search for "zurich" finds "Zürich".
inline QString folded(const QString& text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD).toCaseFolded();
    QString result;
    result.reserve(decomposed.size());
    for (const QChar character : decomposed)
    {
        if (character.category() == QChar::Mark_NonSpacing) continue;
        result.append(character);
    }
    return result;
}

inline bool anyFeatureFilter(const Filters& filters)
{
    return filters.p2p == true || filters.secureCore == true || filters.tor == true;
}

// Every country's cities from the CLI's server list, as `cities list` would
// give them: by country code in capitals, each city with the features of any
// of its servers that the filters go by.
inline QMap<QString, CityList> citiesFromServers(const QList<ServerList::Server>& servers)
{
    QMap<QString, QMap<QString, int>> features;
    for (const ServerList::Server& server : servers)
    {
        if (server.exitCountry.isEmpty() == true || server.city.isEmpty() == true) continue;
        features[server.exitCountry.toUpper()][server.city] |= server.features;
    }
    QMap<QString, CityList> cities;
    for (auto country = features.constBegin(); country != features.constEnd(); ++country)
    {
        CityList list;
        for (auto city = country.value().constBegin(); city != country.value().constEnd(); ++city)
        {
            QStringList names;
            for (const auto& [flag, name] : Detail::filterFeatureNames())
            {
                if ((city.value() & flag) != 0)
                {
                    names.append(name);
                }
            }
            list.append({city.key(), names.join(QStringLiteral(", "))});
        }
        cities.insert(country.key(), list);
    }
    return cities;
}

// The countries to list, and their cities, for the search and the filters,
// sorted by `key` (see LocationSort), the user's own country first when that
// is by name from A. A country is found by its name, its code or any of its
// cities; found by its name or code it shows all its cities the filters let
// through, found by cities only those cities.
inline QList<Listed> list(const QList<Country>& countries, const Filters& filters, const IsFavorite& isFavorite,
                          const LocationSort::Key key, const Qt::SortOrder order)
{
    const QString search = folded(filters.search.trimmed());
    const bool featureFilter = anyFeatureFilter(filters);

    QList<Listed> listed;
    QList<LocationSort::Row> rows;
    for (int i = 0; i < countries.size(); ++i)
    {
        const Country& country = countries.at(i);
        const bool foundByName = search.isEmpty() == true || folded(country.name).contains(search) == true
                              || folded(country.code) == search;
        const bool countryFavorite = filters.favoritesOnly == true && isFavorite(country.code, QString()) == true;

        QList<LocationSort::Row> cityRows;
        for (int c = 0; c < country.cities.size(); ++c)
        {
            const City& city = country.cities.at(c);
            if (ServerFilters::cityPassesFilters(city.features, filters.p2p, filters.secureCore, filters.tor) == false)
            {
                continue;
            }
            if (filters.favoritesOnly == true && isFavorite(country.code, city.name) == false) continue;
            if (foundByName == false && folded(city.title).contains(search) == false) continue;
            cityRows.append({.name = city.title, .latency = city.latency, .download = city.download, .index = c});
        }

        bool shown = false;
        if (filters.favoritesOnly == true)
        {
            // Its fastest server or any of its cities, as the search and the features let them through.
            shown = cityRows.isEmpty() == false
                 || (countryFavorite == true && foundByName == true
                     && (featureFilter == false || country.citiesKnown == false));
        }
        else if (foundByName == true)
        {
            // Not known to have none of the features yet.
            shown = featureFilter == false || country.citiesKnown == false || cityRows.isEmpty() == false;
        }
        else
        {
            shown = cityRows.isEmpty() == false;
        }
        if (shown == false) continue;

        listed.append({.country = i,
                       .cities = Detail::sortedIndices(cityRows, key, order),
                       .foundByCity = foundByName == false});
        rows.append({.name = country.name,
                     .latency = country.latency,
                     .download = country.download,
                     .index = static_cast<int>(listed.size()) - 1});
    }

    QList<int> sortedRows = Detail::sortedIndices(rows, key, order);
    if (key == LocationSort::Key::Name && order == Qt::AscendingOrder)
    {
        std::stable_partition(sortedRows.begin(), sortedRows.end(), [&listed, &countries](const int index)
        {
            return countries.at(listed.at(index).country).local;
        });
    }
    QList<Listed> sorted;
    sorted.reserve(listed.size());
    for (const int index : sortedRows)
    {
        sorted.append(listed.at(index));
    }
    return sorted;
}
} // namespace LocationCatalog
