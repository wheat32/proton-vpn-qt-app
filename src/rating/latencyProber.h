#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <optional>
#include "probeSettings.h"

class QTcpSocket;

// ---------------------------------------------------------------------------
// LatencyProber – times a TCP connect to each address, a few times over, a
// set number at once. The handshake is all that is timed: the connection is
// dropped as soon as it is made, so nothing is sent. An address that refuses,
// cannot be reached or takes longer than the timeout loses that try.
// ---------------------------------------------------------------------------
class LatencyProber : public QObject
{
    Q_OBJECT

public:
    struct Result
    {
        QHash<QString, QList<int>> samples; // address -> ms of each try answered
        int tries = 0;
        int lost = 0;
    };

    explicit LatencyProber(QObject* parent = nullptr);

    // Starts a run, canceling the one going. Every address gets
    // settings.tries tries, each round covering them all before the next.
    void start(const QStringList& addresses, const ProbeSettings& settings, quint16 port = ProbeSettings::PORT);
    // Stops the run; finished() is not emitted.
    void cancel();
    [[nodiscard]] bool running() const { return m_total > 0; }

signals:
    void progress(int done, int total);
    void finished(const LatencyProber::Result& result);

private:
    void launchMore();
    void launch(const QString& address);
    // Records a try's outcome (none for a lost one) and starts the next.
    void settle(QTcpSocket* socket, const QString& address, std::optional<int> ms);

    QStringList m_queue;       // one entry per try still to start
    qsizetype m_next = 0;
    int m_total = 0;           // tries in the run; 0 when idle
    int m_done = 0;
    ProbeSettings m_settings;
    quint16 m_port = ProbeSettings::PORT;
    QSet<QTcpSocket*> m_active;
    Result m_result;
};
