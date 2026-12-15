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
// the location for a few seconds. Either way, a VPN that was connected is
// connected again to the same place afterwards. One measurement at a time;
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

    // Measures a city, a country (empty city) or every server (empty country
    // code). Reports through finished(); does nothing while busy().
    void measure(Kind kind, const QString& countryCode, const QString& city);
    // Stops as soon as the VPN is back as it was; finished() follows.
    void cancel();

signals:
    // What is being done, for the progress dialog.
    void stageChanged(const QString& text);
    // Tries done out of all of them, while latency is measured.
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
    void probeLatency();
    void onProbed(const LatencyProber::Result& result);
    void connectToPlace();
    void startDownload();
    void onDownloaded(bool ok, double mbps, const QString& error);
    // Puts the VPN back as it was (connected again, or off), then ends.
    void leave();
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
    std::optional<ConnectRequest> m_resume;  // where to connect again after
    bool m_controlsConnection = false;
    bool m_canceled = false;
    // The outcome, reported once the VPN is back as it was.
    bool m_ok = false;
    QString m_message;
    QElapsedTimer m_sinceFullRun;
};
