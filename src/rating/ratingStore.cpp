#include "ratingStore.h"
#include "../appConfig.h"
#include "../jsonFile.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <initializer_list>
#include <utility>

namespace
{
// Raised when the file's layout changes; a file of another version is ignored.
constexpr int FILE_VERSION = 1;

const QString VERSION_KEY            = QStringLiteral("version");
const QString LATENCY_BY_ADDRESS     = QStringLiteral("latency_by_address");
const QString LATENCY_BY_LOCATION    = QStringLiteral("latency_by_location");
const QString DOWNLOAD_BY_SERVER     = QStringLiteral("download_by_server");
const QString DOWNLOAD_BY_LOCATION   = QStringLiteral("download_by_location");
const QString VALUE_KEY              = QStringLiteral("value");
const QString MEASURED_AT_KEY        = QStringLiteral("measured_at");
const QString SERVER_KEY             = QStringLiteral("server");
const QString COUNT_KEY              = QStringLiteral("count");

QString filePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/ProtonVPN-Qt/measurements.json");
}

QJsonObject toJson(const QHash<QString, RatingStore::Reading>& readings)
{
    QJsonObject obj;
    for (auto it = readings.constBegin(); it != readings.constEnd(); ++it)
    {
        QJsonObject reading;
        reading[VALUE_KEY] = it->value;
        reading[MEASURED_AT_KEY] = it->measuredAt.toString(Qt::ISODate);
        if (it->server.isEmpty() == false)
        {
            reading[SERVER_KEY] = it->server;
        }
        if (it->count > 0)
        {
            reading[COUNT_KEY] = it->count;
        }
        obj[it.key()] = reading;
    }
    return obj;
}

QHash<QString, RatingStore::Reading> fromJson(const QJsonObject& obj)
{
    QHash<QString, RatingStore::Reading> readings;
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it)
    {
        const QJsonObject reading = it->toObject();
        const QDateTime measuredAt = QDateTime::fromString(reading.value(MEASURED_AT_KEY).toString(), Qt::ISODate);
        if (measuredAt.isValid() == false || reading.value(VALUE_KEY).isDouble() == false) continue;
        readings.insert(it.key(), {.value = reading.value(VALUE_KEY).toDouble(),
                                   .measuredAt = measuredAt.toUTC(),
                                   .server = reading.value(SERVER_KEY).toString(),
                                   .count = reading.value(COUNT_KEY).toInt()});
    }
    return readings;
}
} // namespace

RatingStore& RatingStore::instance()
{
    static RatingStore store;
    return store;
}

RatingStore::RatingStore(QObject* parent)
    : QObject(parent), m_forgetOld(AppConfig::instance().forgetOldMeasurements())
{
    load();
    forgetOld();
}

// static
QString RatingStore::locationKey(const QString& countryCode, const QString& city)
{
    return countryCode.toUpper() + QLatin1Char('|') + city.toCaseFolded();
}

bool RatingStore::isOld(const Reading& reading, const QDateTime& now) const
{
    return m_forgetOld == true && reading.measuredAt.secsTo(now) > MAX_AGE_SECONDS;
}

std::optional<RatingStore::Reading> RatingStore::fresh(const QHash<QString, Reading>& readings,
                                                       const QString& key) const
{
    const auto found = readings.constFind(key);
    if (found == readings.constEnd() || isOld(*found, QDateTime::currentDateTimeUtc()) == true)
    {
        return std::nullopt;
    }
    return *found;
}

std::optional<RatingStore::Reading> RatingStore::latencyAt(const QString& countryCode, const QString& city) const
{
    return fresh(m_latencyByLocation, locationKey(countryCode, city));
}

std::optional<RatingStore::Reading> RatingStore::downloadAt(const QString& countryCode, const QString& city) const
{
    return fresh(m_downloadByLocation, locationKey(countryCode, city));
}

std::optional<RatingStore::Reading> RatingStore::downloadOfServer(const QString& server) const
{
    return fresh(m_downloadByServer, server);
}

std::optional<RatingStore::Reading> RatingStore::latencyOfAddress(const QString& address) const
{
    return fresh(m_latencyByAddress, address);
}

QHash<QString, double> RatingStore::serverDownloads() const
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QHash<QString, double> speeds;
    for (auto it = m_downloadByServer.constBegin(); it != m_downloadByServer.constEnd(); ++it)
    {
        if (isOld(*it, now) == true) continue;
        speeds.insert(it.key(), it->value);
    }
    return speeds;
}

QHash<QString, int> RatingStore::addressLatencies() const
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QHash<QString, int> latencies;
    for (auto it = m_latencyByAddress.constBegin(); it != m_latencyByAddress.constEnd(); ++it)
    {
        if (isOld(*it, now) == true) continue;
        latencies.insert(it.key(), static_cast<int>(it->value));
    }
    return latencies;
}

bool RatingStore::isEmpty() const
{
    return m_latencyByAddress.isEmpty() == true && m_latencyByLocation.isEmpty() == true
        && m_downloadByServer.isEmpty() == true && m_downloadByLocation.isEmpty() == true;
}

void RatingStore::recordLatency(const QHash<QString, int>& byAddress,
                                const QList<LatencyStats::LocationLatency>& locations,
                                const QDateTime& measuredAt)
{
    const QDateTime at = measuredAt.toUTC();
    for (auto it = byAddress.constBegin(); it != byAddress.constEnd(); ++it)
    {
        m_latencyByAddress.insert(it.key(), {.value = static_cast<double>(it.value()), .measuredAt = at, .server = {}});
    }
    for (const LatencyStats::LocationLatency& location : locations)
    {
        m_latencyByLocation.insert(locationKey(location.countryCode, location.city),
                                   {.value = static_cast<double>(location.ms), .measuredAt = at, .server = {}});
    }
    save();
    emit changed();
}

void RatingStore::recordDownload(const QString& server, const double mbps,
                                 const QList<DownloadStats::LocationDownload>& locations, const QDateTime& measuredAt)
{
    const QDateTime at = measuredAt.toUTC();
    if (server.isEmpty() == false)
    {
        m_downloadByServer.insert(server, {.value = mbps, .measuredAt = at, .server = server, .count = 0});
    }
    for (const DownloadStats::LocationDownload& location : locations)
    {
        m_downloadByLocation.insert(locationKey(location.countryCode, location.city),
                                    {.value = location.mbps, .measuredAt = at, .server = location.server,
                                     .count = location.count});
    }
    save();
    emit changed();
}

void RatingStore::clear()
{
    if (isEmpty() == true) return;
    m_latencyByAddress.clear();
    m_latencyByLocation.clear();
    m_downloadByServer.clear();
    m_downloadByLocation.clear();
    save();
    emit changed();
}

void RatingStore::setForgetOld(const bool on)
{
    if (m_forgetOld == on) return;
    m_forgetOld = on;
    forgetOld();
    // What the getters leave out changed either way.
    emit changed();
}

void RatingStore::forgetOld(const QDateTime& now)
{
    if (m_forgetOld == false) return;
    qsizetype removed = 0;
    for (QHash<QString, Reading>* readings : {&m_latencyByAddress, &m_latencyByLocation,
                                              &m_downloadByServer, &m_downloadByLocation})
    {
        removed += readings->removeIf([this, &now](const std::pair<const QString&, Reading&>& entry)
        {
            return isOld(entry.second, now);
        });
    }
    if (removed > 0)
    {
        save();
        emit changed();
    }
}

void RatingStore::reload()
{
    load();
    emit changed();
}

void RatingStore::load()
{
    m_latencyByAddress.clear();
    m_latencyByLocation.clear();
    m_downloadByServer.clear();
    m_downloadByLocation.clear();

    QFile file(filePath());
    if (file.open(QIODevice::ReadOnly) == false) return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    if (root.value(VERSION_KEY).toInt() != FILE_VERSION) return;

    m_latencyByAddress   = fromJson(root.value(LATENCY_BY_ADDRESS).toObject());
    m_latencyByLocation  = fromJson(root.value(LATENCY_BY_LOCATION).toObject());
    m_downloadByServer   = fromJson(root.value(DOWNLOAD_BY_SERVER).toObject());
    m_downloadByLocation = fromJson(root.value(DOWNLOAD_BY_LOCATION).toObject());
}

void RatingStore::save() const
{
    QJsonObject root;
    root[VERSION_KEY]          = FILE_VERSION;
    root[LATENCY_BY_ADDRESS]   = toJson(m_latencyByAddress);
    root[LATENCY_BY_LOCATION]  = toJson(m_latencyByLocation);
    root[DOWNLOAD_BY_SERVER]   = toJson(m_downloadByServer);
    root[DOWNLOAD_BY_LOCATION] = toJson(m_downloadByLocation);
    (void)JsonFile::write(filePath(), QJsonDocument(root));
}
