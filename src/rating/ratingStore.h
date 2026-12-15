#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <optional>
#include "downloadStats.h"
#include "latencyStats.h"

// ---------------------------------------------------------------------------
// RatingStore – the latency and download speed measured for each location,
// kept between runs in $XDG_DATA_HOME/ProtonVPN-Qt/measurements.json.
// Latency is also kept per entry address, which servers share, so each
// server's can be worked out; download speed per server a test went through,
// and per location as the median of its servers' (see DownloadStats).
// While forgetting is on (the default), results over a day old are dropped.
// ---------------------------------------------------------------------------
class RatingStore : public QObject
{
    Q_OBJECT

public:
    struct Reading
    {
        double value = 0.0;    // ms or Mbps
        QDateTime measuredAt;  // UTC
        QString server;        // the server a download test went through
        int count = 0;         // a location's download speed: how many servers' it is the median of
    };

    static constexpr qint64 MAX_AGE_SECONDS = 24 * 60 * 60;

    static RatingStore& instance();

    // A location's latency or download speed; an empty city is the country's.
    [[nodiscard]] std::optional<Reading> latencyAt(const QString& countryCode, const QString& city) const;
    [[nodiscard]] std::optional<Reading> downloadAt(const QString& countryCode, const QString& city) const;
    [[nodiscard]] std::optional<Reading> downloadOfServer(const QString& server) const;
    // Every entry address's latency (ms), for LatencyStats::serverLatency().
    [[nodiscard]] QHash<QString, int> addressLatencies() const;
    // One entry address's latency, with when it was measured.
    [[nodiscard]] std::optional<Reading> latencyOfAddress(const QString& address) const;
    // Every server's download speed (Mbps), for DownloadStats::medians().
    [[nodiscard]] QHash<QString, double> serverDownloads() const;
    [[nodiscard]] bool isEmpty() const;

    // One run's results, saved once. Replaces what these addresses and
    // locations had; the rest is kept.
    void recordLatency(const QHash<QString, int>& byAddress,
                       const QList<LatencyStats::LocationLatency>& locations, const QDateTime& measuredAt);
    // A test through `server`, and the medians of the locations it is in.
    void recordDownload(const QString& server, double mbps, const QList<DownloadStats::LocationDownload>& locations,
                        const QDateTime& measuredAt);
    void clear();

    // AppConfig::forgetOldMeasurements(), read at the start; turning it on
    // drops the old results.
    void setForgetOld(bool on);
    // Drops what is over MAX_AGE_SECONDS old at `now`, if forgetting is on.
    void forgetOld(const QDateTime& now = QDateTime::currentDateTimeUtc());
    // Reads the file again (for tests).
    void reload();

signals:
    void changed();

private:
    explicit RatingStore(QObject* parent = nullptr);
    void load();
    void save() const;
    [[nodiscard]] std::optional<Reading> fresh(const QHash<QString, Reading>& readings, const QString& key) const;
    [[nodiscard]] bool isOld(const Reading& reading, const QDateTime& now) const;
    static QString locationKey(const QString& countryCode, const QString& city);

    QHash<QString, Reading> m_latencyByAddress;
    QHash<QString, Reading> m_latencyByLocation;
    QHash<QString, Reading> m_downloadByServer;
    QHash<QString, Reading> m_downloadByLocation;
    bool m_forgetOld = true;
};
