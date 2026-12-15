#include "serverRater.h"
#include "downloadProbe.h"
#include "latencyStats.h"
#include "ratingStore.h"
#include "../appConfig.h"
#include "../debug.h"
#include "../geoUtils.h"
#include "../vpnManager.h"
#include "../cli/serverListCache.h"
#include "../cli/statusMonitor.h"

#include <QDateTime>
#include <QSet>
#include <QTimer>
#include <algorithm>

namespace
{
// A connect for a download test that has not finished by then is given up.
constexpr int CONNECT_TIMEOUT_MS = 60000;
constexpr int MS_PER_SECOND = 1000;
// The download speed in the log.
constexpr int LOG_SPEED_DECIMALS = 1;
} // namespace

ServerRater::ServerRater(VpnManager* manager)
    : QObject(manager), m_manager(manager), m_prober(new LatencyProber(this)), m_connectTimeout(new QTimer(this))
{
    m_connectTimeout->setSingleShot(true);
    m_connectTimeout->setInterval(CONNECT_TIMEOUT_MS);
    connect(m_connectTimeout, &QTimer::timeout, this, [this]()
    {
        if (m_phase != Phase::Connecting) return;
        m_message = tr("Connecting to %1 took too long.").arg(placeName(m_countryCode, m_city));
        leave();
    });
    connect(m_manager, &VpnManager::connectionStateChanged, this, [this](const VpnState state, const QString&)
    {
        onStateChanged(state);
    });
    connect(m_prober, &LatencyProber::progress, this, &ServerRater::progress);
    connect(m_prober, &LatencyProber::finished, this, &ServerRater::onProbed);
}

// static
bool ServerRater::vpnIsOff(const VpnState state)
{
    return state == VpnState::Disconnected || state == VpnState::Error;
}

int ServerRater::secondsUntilFullRun() const
{
    if (m_sinceFullRun.isValid() == false)
    {
        return 0;
    }
    const qint64 waited = m_sinceFullRun.elapsed() / MS_PER_SECOND;
    return static_cast<int>(std::max<qint64>(0, FULL_RUN_COOLDOWN_S - waited));
}

void ServerRater::measure(const Kind kind, const QString& countryCode, const QString& city)
{
    if (busy() == true) return;
    m_kind = kind;
    m_countryCode = countryCode.toUpper();
    m_city = city;
    m_canceled = false;
    m_ok = false;
    m_message.clear();
    m_resume.reset();

    const VpnState state = m_manager->currentState();
    if (state == VpnState::Connected)
    {
        m_resume = m_manager->currentLocationRequest();
    }
    else if (vpnIsOff(state) == false)
    {
        end(false, tr("The VPN is connecting or disconnecting. Try again once it has finished."));
        return;
    }
    DBG_APP(QStringLiteral("Measuring %1 of %2%3.")
                .arg(kind == Kind::Latency ? QStringLiteral("latency") : QStringLiteral("download speed"),
                     m_countryCode.isEmpty() == true ? QStringLiteral("every server") : m_countryCode,
                     m_city.isEmpty() == true ? QString() : QStringLiteral(" / ") + m_city));

    if (kind == Kind::Download)
    {
        connectToPlace();
        return;
    }
    if (state == VpnState::Connected)
    {
        m_controlsConnection = true;
        setPhase(Phase::Disconnecting, tr("Disconnecting the VPN…"));
        m_manager->disconnectVpn();
        return;
    }
    loadServers();
}

void ServerRater::cancel()
{
    if (busy() == false || m_canceled == true) return;
    DBG_APP(QStringLiteral("Measurement canceled."));
    m_canceled = true;
    m_ok = false;
    m_message.clear();
    switch (m_phase)
    {
        case Phase::LoadingServers:
        case Phase::Probing:
            m_prober->cancel();
            leave();
            break;

        case Phase::Connecting:
            m_connectTimeout->stop();
            leave();
            break;

        case Phase::Downloading:
            m_download->cancel();
            leave();
            break;

        default:
            // Disconnecting goes on to leave() when it is done; leaving and
            // resuming end on their own.
            break;
    }
}

void ServerRater::setPhase(const Phase phase, const QString& stage)
{
    m_phase = phase;
    emit stageChanged(stage);
}

void ServerRater::onStateChanged(const VpnState state)
{
    switch (m_phase)
    {
        case Phase::Disconnecting:
            if (state == VpnState::Disconnected)
            {
                if (m_canceled == true)
                {
                    leave();
                }
                else
                {
                    loadServers();
                }
            }
            else if (state == VpnState::Error || state == VpnState::Connected)
            {
                // Still connected, as far as anyone knows: nothing to go back to.
                m_resume.reset();
                end(false, tr("The VPN could not be disconnected, so nothing was measured."));
            }
            break;

        case Phase::LoadingServers:
        case Phase::Probing:
            if (vpnIsOff(state) == true) return;
            // Someone connected: through the VPN the answers would be wrong.
            m_prober->cancel();
            m_resume.reset();
            end(false, tr("The measurement was stopped because the VPN started connecting."));
            break;

        case Phase::Connecting:
            if (state == VpnState::Connected)
            {
                m_connectTimeout->stop();
                startDownload();
            }
            else if (state == VpnState::Error)
            {
                m_connectTimeout->stop();
                m_message = tr("Could not connect to %1.").arg(placeName(m_countryCode, m_city));
                leave();
            }
            else if (state == VpnState::Disconnecting)
            {
                // Someone else's disconnect: it stands.
                m_connectTimeout->stop();
                m_resume.reset();
                end(false, tr("The test was stopped because the VPN was disconnected."));
            }
            break;

        case Phase::Downloading:
            if (state == VpnState::Connected) return;
            m_download->cancel();
            if (state == VpnState::Disconnecting)
            {
                m_resume.reset();
                end(false, tr("The test was stopped because the VPN was disconnected."));
                return;
            }
            m_message = tr("The VPN connection dropped during the test.");
            leave();
            break;

        case Phase::Leaving:
            if (state == VpnState::Disconnected || state == VpnState::Error)
            {
                end(m_ok, m_message);
            }
            break;

        case Phase::Resuming:
            if (state == VpnState::Connected)
            {
                end(m_ok, m_message);
            }
            else if (state == VpnState::Error || state == VpnState::Disconnecting)
            {
                QString message = m_message;
                if (state == VpnState::Error)
                {
                    message += (message.isEmpty() == true ? QString() : QStringLiteral("\n\n"))
                             + tr("Could not connect you again to %1.").arg(resumeName());
                }
                end(m_ok, message);
            }
            break;

        default:
            break;
    }
}

void ServerRater::loadServers()
{
    setPhase(Phase::LoadingServers, tr("Reading the server list…"));
    ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == true)
    {
        probeLatency();
        return;
    }
    connect(&cache, &ServerListCache::loaded, this, [this]()
    {
        if (m_phase == Phase::LoadingServers)
        {
            probeLatency();
        }
    }, Qt::SingleShotConnection);
    cache.reload();
}

void ServerRater::probeLatency()
{
    const ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == false)
    {
        m_message = tr("The Proton VPN CLI's server list could not be read.");
        leave();
        return;
    }

    m_servers = m_countryCode.isEmpty() == true ? cache.servers()
                                                : ServerList::serversAt(cache.servers(), m_countryCode, m_city);
    QStringList addresses;
    QSet<QString> seen;
    for (const ServerList::Server& server : std::as_const(m_servers))
    {
        if (server.online == false) continue;
        for (const ServerList::Node& node : server.nodes)
        {
            if (node.online == false || node.entryIp.isEmpty() == true || seen.contains(node.entryIp) == true) continue;
            seen.insert(node.entryIp);
            addresses << node.entryIp;
        }
    }
    if (addresses.isEmpty() == true)
    {
        m_message = tr("No servers here are online to measure.");
        leave();
        return;
    }

    const ProbeSettings settings = ProbeSettings::forSpeed(AppConfig::instance().measurementSpeed());
    DBG_APP(QStringLiteral("Measuring latency to %1 addresses: %2 at a time, %3 tries each.")
                .arg(addresses.size()).arg(settings.concurrency).arg(settings.tries));
    setPhase(Phase::Probing, tr("Measuring latency…"));
    m_prober->start(addresses, settings);
}

void ServerRater::onProbed(const LatencyProber::Result& result)
{
    if (m_phase != Phase::Probing) return;
    DBG_APP(QStringLiteral("Latency measured: %1 of %2 tries unanswered.").arg(result.lost).arg(result.tries));
    if (LatencyStats::runUsable(result.tries, result.lost) == false)
    {
        m_message = tr("Most of the servers did not answer, so nothing was saved. Your network may be "
                       "blocking the connections, or too many were made at once: try a slower "
                       "Latency Measurement setting in Settings.");
        leave();
        return;
    }

    QHash<QString, int> byAddress;
    for (auto it = result.samples.constBegin(); it != result.samples.constEnd(); ++it)
    {
        const std::optional<int> ms = LatencyStats::median(it.value());
        if (ms.has_value() == true)
        {
            byAddress.insert(it.key(), *ms);
        }
    }
    const QList<LatencyStats::LocationLatency> locations =
        LatencyStats::byLocation(m_servers, byAddress, m_city.isEmpty());
    RatingStore::instance().recordLatency(byAddress, locations, QDateTime::currentDateTimeUtc());
    if (m_countryCode.isEmpty() == true)
    {
        m_sinceFullRun.start();
    }
    m_ok = true;
    leave();
}

void ServerRater::connectToPlace()
{
    m_controlsConnection = true;
    setPhase(Phase::Connecting, tr("Connecting to %1…").arg(placeName(m_countryCode, m_city)));
    m_connectTimeout->start();
    m_manager->connectVpn(m_countryCode, m_city);
}

void ServerRater::startDownload()
{
    setPhase(Phase::Downloading, tr("Measuring the download speed…"));
    if (m_download != nullptr)
    {
        m_download->deleteLater();
    }
    // A new one each time: see DownloadProbe.
    m_download = new DownloadProbe(this);
    connect(m_download, &DownloadProbe::finished, this, &ServerRater::onDownloaded);
    m_download->start();
}

void ServerRater::onDownloaded(const bool ok, const double mbps, const QString& error)
{
    if (m_phase != Phase::Downloading) return;
    if (ok == true)
    {
        const QString server = StatusMonitor::parseServerName(m_manager->connectedServer());
        DBG_APP(QStringLiteral("Download speed through %1: %2 Mbps.")
                    .arg(server.isEmpty() == true ? QStringLiteral("an unknown server") : server)
                    .arg(mbps, 0, 'f', LOG_SPEED_DECIMALS));
        RatingStore::instance().recordDownload(m_countryCode, m_city, server, mbps, QDateTime::currentDateTimeUtc());
        m_ok = true;
    }
    else
    {
        DBG_APP(QStringLiteral("Download test failed: ") + error);
        m_message = tr("The download test did not work: %1").arg(error);
    }
    leave();
}

void ServerRater::leave()
{
    if (m_resume.has_value() == true)
    {
        m_controlsConnection = true;
        setPhase(Phase::Resuming, tr("Connecting you again to %1…").arg(resumeName()));
        m_manager->connectTo(*m_resume);
        return;
    }
    if (vpnIsOff(m_manager->currentState()) == false)
    {
        setPhase(Phase::Leaving, tr("Disconnecting…"));
        m_manager->disconnectVpn();
        return;
    }
    end(m_ok, m_message);
}

void ServerRater::end(const bool ok, const QString& message)
{
    m_phase = Phase::Idle;
    m_controlsConnection = false;
    m_resume.reset();
    m_servers.clear();
    emit finished(ok, message);
}

// static
QString ServerRater::placeName(const QString& countryCode, const QString& city)
{
    if (countryCode.isEmpty() == true)
    {
        return tr("every server");
    }
    const QString country = GeoUtils::countryCodeToName(countryCode);
    if (city.isEmpty() == true)
    {
        return country;
    }
    return tr("%1, %2").arg(GeoUtils::cityWithRegion(countryCode, city), country);
}

QString ServerRater::resumeName() const
{
    if (m_resume.has_value() == false)
    {
        return QString();
    }
    if (m_resume->server.isEmpty() == false)
    {
        return m_resume->server;
    }
    if (m_resume->country.isEmpty() == true)
    {
        return tr("the fastest server");
    }
    return placeName(m_resume->country, m_resume->city);
}
