#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <optional>
#include "latencyProber.h"
#include "../cli/connectQueue.h"
#include "../cli/serverList.h"
#include "../vpnState.h"

class DownloadProbe;
class QTimer;
class VpnManager;

// ---------------------------------------------------------------------------
// ServerRater – measures servers and saves the results in RatingStore.
//
// Latency is measured with the VPN off: through it every server would seem as
// near as the one connected to. Download speed is measured by connecting to
// a city for a few seconds, or for a country to each of its servers in turn
// (see DownloadStats::targets()), each result saved as it comes. Either way, a
// VPN that was connected is connected again to the same place afterwards. One measurement at a time;
// MainWindow sends no notifications while one has the VPN connecting or
// disconnecting (controlsConnection()).
// ---------------------------------------------------------------------------
class ServerRater : public QObject
{
    Q_OBJECT

public:
    enum class Kind
    {
        Latency,
        Download
    };

    // Between two measurements of every server's latency: back-to-back runs
    // of thousands of connections can swamp a home router.
    static constexpr int FULL_RUN_COOLDOWN_S = 60;
    // Roughly how long a country's download test spends on each server:
    // switching to it (2.5 to 3 s) and the test (4 s), as measured on a
    // 200 Mbps line.
    static constexpr int SECONDS_PER_SERVER = 8;

    explicit ServerRater(VpnManager* manager);

    [[nodiscard]] bool busy() const { return m_phase != Phase::Idle; }
    [[nodiscard]] bool controlsConnection() const { return m_controlsConnection; }
    // Seconds until every server's latency may be measured again; 0 for now.
    [[nodiscard]] int secondsUntilFullRun() const;
    // Whether a measurement can start in `state`: Error counts as off, as it
    // stays on screen after a failed connect until something else happens.
    static bool vpnIsOff(VpnState state);
    // "Secaucus, New Jersey, United States", "United States", or for an empty
    // country code "every server".
    static QString placeName(const QString& countryCode, const QString& city);
    // Whether measuring this place would run through the connection as it is:
    // a city's download speed while connected to one of its servers. Nothing
    // is switched, so there is nothing to ask about or go back to.
    [[nodiscard]] bool measuresThroughConnection(Kind kind, const QString& countryCode, const QString& city) const;

    // Measures a city, a country (empty city) or every server (empty country
    // code). Reports through finished(); does nothing while busy().
    void measure(Kind kind, const QString& countryCode, const QString& city);
    // Stops as soon as the VPN is back as it was; finished() follows.
    void cancel();

signals:
    // What is being done, for the progress dialog.
    void stageChanged(const QString& text);
    // Tries done out of all of them while latency is measured; servers done
    // out of all of them in a country's download test.
    void progress(int done, int total);
    // `message` says what went wrong, or what else happened; a canceled
    // measurement has neither `ok` nor a message.
    void finished(bool ok, const QString& message);

private:
    enum class Phase
    {
        Idle,
        Disconnecting,   // before measuring latency
        LoadingServers,
        Probing,
        Connecting,      // to the place whose download speed is measured
        Downloading,
        Leaving,         // disconnecting after a download test
        Resuming         // connecting again to where the VPN was
    };

    void onStateChanged(VpnState state);
    void setPhase(Phase phase, const QString& stage);
    void loadServers();
    void onServersLoaded();
    void probeLatency();
    void onProbed(const LatencyProber::Result& result);
    void startDownloads();
    void connectToPlace();
    // A country's test: the next of its servers, or the end.
    void nextServer();
    // Gives up on the server being tested, saying why, and goes on to the next.
    void skipServer(const QString& reason);
    void finishServers();
    // A step of a country's test, with how far it has come.
    void setServerPhase(Phase phase, const QString& stage);
    void startDownload();
    void onDownloaded(bool ok, double mbps, const QString& error);
    void recordDownload(const QString& server, const QString& city, double mbps);
    // Puts the VPN back as it was (connected again, or off), then ends.
    void leave();
    // Whether the VPN is on the very server it was on before: nothing to go back to.
    [[nodiscard]] bool backWhereItWas() const;
    void end(bool ok, const QString& message);
    [[nodiscard]] QString resumeName() const;

    VpnManager* m_manager;
    LatencyProber* m_prober;
    DownloadProbe* m_download = nullptr;
    QTimer* m_connectTimeout;
    Phase m_phase = Phase::Idle;
    Kind m_kind = Kind::Latency;
    QString m_countryCode;
    QString m_city;
    QList<ServerList::Server> m_servers;     // the ones being measured
    // A country's download test: the servers still to test, the one being
    // tested, and how many there are, were measured and could not be.
    bool m_serverRun = false;
    QList<ServerList::Server> m_queue;
    ServerList::Server m_current;
    int m_total = 0;
    int m_measured = 0;
    int m_failed = 0;
    // The test through the current connection was tried a second time.
    bool m_retried = false;
    std::optional<ConnectRequest> m_resume;  // where to connect again after
    // The test runs through the user's own connection, which is left as it is.
    bool m_keepsConnection = false;
    bool m_controlsConnection = false;
    bool m_canceled = false;
    // The outcome, reported once the VPN is back as it was.
    bool m_ok = false;
    QString m_message;
    QElapsedTimer m_sinceFullRun;
};
