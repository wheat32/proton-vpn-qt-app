#include "downloadProbe.h"
#include "../debug.h"

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

namespace
{
// Enough for the window at most speeds; a faster line asks again. Cloudflare
// refuses 100 MB or more (403), so this stays well under that.
const QString SPEED_TEST_URL = QStringLiteral("https://speed.cloudflare.com/__down?bytes=50000000");
// A connection that has carried nothing by then is reported as not working.
constexpr int FIRST_BYTE_TIMEOUT_MS = 10000;
constexpr int MS_PER_SECOND = 1000;
// After the window, in case the data stops coming in the middle of it.
constexpr int WINDOW_GRACE_MS = 500;
} // namespace

DownloadProbe::DownloadProbe(QObject* parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)), m_deadline(new QTimer(this))
{
    // Straight out through the VPN, even with a proxy set for the desktop.
    m_network->setProxy(QNetworkProxy::NoProxy);
    m_deadline->setSingleShot(true);
    connect(m_deadline, &QTimer::timeout, this, [this]()
    {
        if (m_sinceFirstByte.isValid() == false)
        {
            finish(false, tr("No data came through the VPN connection within %n seconds.", nullptr,
                             FIRST_BYTE_TIMEOUT_MS / MS_PER_SECOND));
            return;
        }
        // The window is over and stalled data counts as slow.
        finish(true, QString());
    });
}

// static
QUrl DownloadProbe::defaultUrl()
{
    return QUrl(SPEED_TEST_URL);
}

void DownloadProbe::start(const QUrl& url)
{
    cancel();
    m_url = url;
    m_meter = ThroughputMeter();
    m_sinceFirstByte.invalidate();
    m_running = true;
    m_deadline->start(FIRST_BYTE_TIMEOUT_MS);
    request();
}

void DownloadProbe::cancel()
{
    m_running = false;
    m_deadline->stop();
    if (m_reply != nullptr)
    {
        QNetworkReply* reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void DownloadProbe::request()
{
    QNetworkRequest req(m_url);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setHeader(QNetworkRequest::UserAgentHeader, QCoreApplication::applicationName());
    m_reply = m_network->get(req);
    connect(m_reply, &QNetworkReply::readyRead, this, &DownloadProbe::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &DownloadProbe::onReplyFinished);
}

void DownloadProbe::onReadyRead()
{
    if (m_reply == nullptr) return;
    const qint64 bytes = m_reply->skip(m_reply->bytesAvailable());
    if (bytes <= 0) return;
    if (m_sinceFirstByte.isValid() == false)
    {
        m_sinceFirstByte.start();
        m_deadline->start(static_cast<int>(ThroughputMeter::DEFAULT_WARM_UP_MS + ThroughputMeter::DEFAULT_WINDOW_MS)
                          + WINDOW_GRACE_MS);
        return;
    }
    const qint64 elapsed = m_sinceFirstByte.elapsed();
    m_meter.add(elapsed, bytes);
    if (m_meter.done(elapsed) == true)
    {
        finish(true, QString());
    }
}

void DownloadProbe::onReplyFinished()
{
    if (m_reply == nullptr) return;
    QNetworkReply* reply = m_reply;
    m_reply = nullptr;
    reply->deleteLater();
    if (m_running == false) return;
    if (reply->error() != QNetworkReply::NoError)
    {
        // Qt's own text is English only (its translations are not loaded), so it goes to the log.
        DBG_APP(QStringLiteral("Speed test download failed: ") + reply->errorString());
        finish(false, describeError(reply->error()));
        return;
    }
    // All of it arrived before the window was over: ask for more.
    request();
}

// static
QString DownloadProbe::describeError(const QNetworkReply::NetworkError error)
{
    switch (error)
    {
        case QNetworkReply::HostNotFoundError:
            return tr("The speed test server could not be found.");

        case QNetworkReply::ConnectionRefusedError:
        case QNetworkReply::RemoteHostClosedError:
            return tr("The speed test server closed the connection.");

        case QNetworkReply::TimeoutError:
            return tr("The speed test server did not answer in time.");

        case QNetworkReply::ContentAccessDenied:
            return tr("The speed test server refused the download.");

        case QNetworkReply::SslHandshakeFailedError:
            return tr("A secure connection to the speed test server could not be made.");

        default:
            return tr("The download from the speed test server failed (network error %1).")
                .arg(static_cast<int>(error));
    }
}

void DownloadProbe::finish(const bool ok, const QString& error)
{
    if (m_running == false) return;
    const double mbps = m_meter.mbps();
    cancel();
    emit finished(ok, mbps, error);
}
