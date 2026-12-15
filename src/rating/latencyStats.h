#pragma once

// latencyStats.h
// Turns the answers of a latency measurement into numbers: a median per
// address, per server and per location, and whether the run as a whole can
// be trusted.

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#include "../cli/serverList.h"

namespace LatencyStats
{
namespace Detail
{
// A run where more of the tries than this went unanswered says more about the
// network (or a router swamped by the connections) than about the servers.
constexpr double MAX_LOST_SHARE = 0.5;
constexpr qsizetype HALF = 2;
} // namespace Detail

// The middle sample, or the mean of the middle two, rounded; none for no samples.
inline std::optional<int> median(QList<int> samples)
{
    if (samples.isEmpty() == true)
    {
        return std::nullopt;
    }
    std::sort(samples.begin(), samples.end());
    const qsizetype middle = samples.size() / Detail::HALF;
    if (samples.size() % Detail::HALF != 0)
    {
        return samples.at(middle);
    }
    return static_cast<int>(std::lround((samples.at(middle - 1) + samples.at(middle)) / static_cast<double>(Detail::HALF)));
}

// Whether a run is kept: not when most of its tries went unanswered.
inline bool runUsable(const int tries, const int lost)
{
    return tries > 0 && lost <= tries * Detail::MAX_LOST_SHARE;
}

// A server's latency: the median of its entry addresses' that answered.
inline std::optional<int> serverLatency(const ServerList::Server& server, const QHash<QString, int>& byAddress)
{
    QList<int> values;
    for (const QString& address : server.entryIps)
    {
        const auto found = byAddress.constFind(address);
        if (found != byAddress.constEnd())
        {
            values << *found;
        }
    }
    return median(values);
}

// Whether a server counts toward its city's and country's latency: online,
// and not Secure Core, whose traffic enters in another country.
inline bool countsForLocation(const ServerList::Server& server)
{
    return server.online == true && (server.features & ServerList::SecureCore) == 0;
}

struct LocationLatency
{
    QString countryCode;
    QString city;          // empty for the country as a whole
    int ms = 0;
};

// The latency of each city among `servers`, the median of its servers', and
// with `wholeCountries` that of each country too. Sorted by country, then
// city, the country first; a location none of whose servers answered is left out.
inline QList<LocationLatency> byLocation(const QList<ServerList::Server>& servers,
                                         const QHash<QString, int>& byAddress, const bool wholeCountries)
{
    QMap<std::pair<QString, QString>, QList<int>> values;
    for (const ServerList::Server& server : servers)
    {
        if (countsForLocation(server) == false) continue;
        const std::optional<int> latency = serverLatency(server, byAddress);
        if (latency.has_value() == false) continue;
        const QString country = server.exitCountry.toUpper();
        if (server.city.isEmpty() == false)
        {
            values[{country, server.city}] << *latency;
        }
        if (wholeCountries == true)
        {
            values[{country, QString()}] << *latency;
        }
    }

    QList<LocationLatency> locations;
    for (auto it = values.constBegin(); it != values.constEnd(); ++it)
    {
        locations.append({.countryCode = it.key().first, .city = it.key().second, .ms = *median(it.value())});
    }
    return locations;
}
} // namespace LatencyStats
