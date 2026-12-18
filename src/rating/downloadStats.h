#pragma once

// downloadStats.h
// Download speed tests: which servers a country's test goes through, and the
// download speed of a city and of a country, the median of their servers'.

#include <QHash>
#include <QList>
#include <QString>
#include <algorithm>
#include <optional>
#include "latencyStats.h"
#include "../cli/serverList.h"

namespace DownloadStats
{
namespace Detail
{
constexpr qsizetype HALF = 2;
} // namespace Detail

// The middle value, or the mean of the middle two; none for no values.
inline std::optional<double> median(QList<double> values)
{
    if (values.isEmpty() == true)
    {
        return std::nullopt;
    }
    std::sort(values.begin(), values.end());
    const qsizetype middle = values.size() / Detail::HALF;
    if (values.size() % Detail::HALF != 0)
    {
        return values.at(middle);
    }
    return (values.at(middle - 1) + values.at(middle)) / static_cast<double>(Detail::HALF);
}

// The servers a country's test goes through, by name: every online one but
// Secure Core, whose traffic enters in another country.
inline QList<ServerList::Server> targets(const QList<ServerList::Server>& servers)
{
    QList<ServerList::Server> chosen;
    for (const ServerList::Server& server : servers)
    {
        if (LatencyStats::countsForLocation(server) == true)
        {
            chosen << server;
        }
    }
    std::sort(chosen.begin(), chosen.end(),
              [](const ServerList::Server& a, const ServerList::Server& b) { return a.name < b.name; });
    return chosen;
}

// Whether a test of `city` in `countryCode` can run through the connection to
// `serverName` as it is: a server there whose result counts for the city (not
// Secure Core, which enters in another country). Connecting there again would
// only drop the connection for nothing.
inline bool connectedThere(const QList<ServerList::Server>& servers, const QString& serverName,
                           const QString& countryCode, const QString& city)
{
    if (serverName.isEmpty() == true || city.isEmpty() == true) return false;
    for (const ServerList::Server& server : servers)
    {
        if (server.name.compare(serverName, Qt::CaseInsensitive) != 0) continue;
        return LatencyStats::countsForLocation(server) == true
            && server.exitCountry.compare(countryCode, Qt::CaseInsensitive) == 0
            && server.city.compare(city, Qt::CaseInsensitive) == 0;
    }
    return false;
}

struct LocationDownload
{
    QString countryCode;
    QString city;      // empty for the country as a whole
    double mbps = 0.0;
    int count = 0;     // how many servers' results the median is of
    QString server;    // that server, when there is only one
};

// After a test through a server in `countryCode` and `city`: the download
// speed of that city and of that country, each the median of the results in
// `byServer` (server name to Mbps) of their servers among `servers`. Secure
// Core servers do not count. The city comes first; one without results, or an
// empty `city`, is left out.
inline QList<LocationDownload> medians(const QList<ServerList::Server>& servers,
                                       const QHash<QString, double>& byServer, const QString& countryCode,
                                       const QString& city)
{
    QList<double> cityValues;
    QList<double> countryValues;
    QString cityServer;
    QString countryServer;
    for (const ServerList::Server& server : servers)
    {
        if ((server.features & ServerList::SecureCore) != 0) continue;
        if (server.exitCountry.compare(countryCode, Qt::CaseInsensitive) != 0) continue;
        const auto found = byServer.constFind(server.name);
        if (found == byServer.constEnd()) continue;
        countryValues << *found;
        countryServer = server.name;
        if (city.isEmpty() == false && server.city.compare(city, Qt::CaseInsensitive) == 0)
        {
            cityValues << *found;
            cityServer = server.name;
        }
    }

    QList<LocationDownload> locations;
    const QString code = countryCode.toUpper();
    if (cityValues.isEmpty() == false)
    {
        locations.append({.countryCode = code, .city = city, .mbps = *median(cityValues),
                          .count = static_cast<int>(cityValues.size()),
                          .server = cityValues.size() == 1 ? cityServer : QString()});
    }
    if (countryValues.isEmpty() == false)
    {
        locations.append({.countryCode = code, .city = QString(), .mbps = *median(countryValues),
                          .count = static_cast<int>(countryValues.size()),
                          .server = countryValues.size() == 1 ? countryServer : QString()});
    }
    return locations;
}
} // namespace DownloadStats
