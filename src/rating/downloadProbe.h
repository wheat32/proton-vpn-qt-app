#pragma once

#include <QElapsedTimer>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include "throughputMeter.h"

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

// ---------------------------------------------------------------------------
// DownloadProbe – measures download speed by fetching from Cloudflare's speed
// test, which answers from a data center near wherever the request leaves the
// VPN. Timing starts at the first byte (a fresh connection can take a few
// seconds to carry traffic); a warm-up second is left out and the next three
// are counted (see ThroughputMeter). Make one per measurement: a connection
// kept open from before a VPN switch would go nowhere.
// ---------------------------------------------------------------------------
class DownloadProbe : public QObject
{
    Q_OBJECT

public:
    explicit DownloadProbe(QObject* parent = nullptr);

    void start(const QUrl& url = defaultUrl());
    // Stops the download; finished() is not emitted.
    void cancel();

    static QUrl defaultUrl();
    // A failed download's reason, in the user's language.
    static QString describeError(QNetworkReply::NetworkError error);

signals:
    // `mbps` is set when `ok`; `error` says what went wrong otherwise.
    void finished(bool ok, double mbps, const QString& error);

private:
    void request();
    void onReadyRead();
    void onReplyFinished();
    void finish(bool ok, const QString& error);

    QNetworkAccessManager* m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
    QTimer* m_deadline = nullptr;   // the first byte's, then the window's end
    QElapsedTimer m_sinceFirstByte;
    ThroughputMeter m_meter;
    QUrl m_url;
    bool m_running = false;
};
