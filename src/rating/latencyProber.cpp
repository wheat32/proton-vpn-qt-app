#include "latencyProber.h"

#include <QNetworkProxy>
#include <QTcpSocket>
#include <QTimer>
#include <cmath>
#include <memory>
#include <utility>

namespace
{
constexpr double NS_PER_MS = 1e6;
} // namespace

LatencyProber::LatencyProber(QObject* parent)
    : QObject(parent)
{
}

void LatencyProber::start(const QStringList& addresses, const ProbeSettings& settings, const quint16 port)
{
    cancel();
    m_settings = settings;
    m_port = port;
    m_result = {};
    for (int round = 0; round < settings.tries; ++round)
    {
        m_queue << addresses;
    }
    m_total = static_cast<int>(m_queue.size());
    m_result.tries = m_total;
    if (m_total == 0)
    {
        emit finished(m_result);
        return;
    }
    launchMore();
}

void LatencyProber::cancel()
{
    const QSet<QTcpSocket*> active = std::exchange(m_active, {});
    for (QTcpSocket* socket : active)
    {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    m_queue.clear();
    m_next = 0;
    m_total = 0;
    m_done = 0;
}

void LatencyProber::launchMore()
{
    while (m_active.size() < m_settings.concurrency && m_next < m_queue.size())
    {
        launch(m_queue.at(m_next));
        ++m_next;
    }
}

void LatencyProber::launch(const QString& address)
{
    QTcpSocket* socket = new QTcpSocket(this);
    // Straight to the server, even with a proxy set for the desktop.
    socket->setProxy(QNetworkProxy::NoProxy);
    m_active.insert(socket);

    std::shared_ptr<QElapsedTimer> clock = std::make_shared<QElapsedTimer>();
    QTimer* timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, this, [this, socket, address]()
    {
        settle(socket, address, std::nullopt);
    });
    connect(socket, &QTcpSocket::connected, this, [this, socket, address, clock]()
    {
        settle(socket, address, static_cast<int>(std::lround(static_cast<double>(clock->nsecsElapsed()) / NS_PER_MS)));
    });
    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket, address]()
    {
        settle(socket, address, std::nullopt);
    });

    timeout->start(m_settings.timeoutMs);
    clock->start();
    socket->connectToHost(address, m_port);
}

void LatencyProber::settle(QTcpSocket* socket, const QString& address, const std::optional<int> ms)
{
    // Once per try: an error can follow the timeout, or the abort below.
    if (m_active.remove(socket) == false) return;
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();

    if (ms.has_value() == true)
    {
        m_result.samples[address] << *ms;
    }
    else
    {
        // Listed, so an address that never answered is still in the result.
        if (m_result.samples.contains(address) == false)
        {
            m_result.samples.insert(address, {});
        }
        ++m_result.lost;
    }
    ++m_done;
    emit progress(m_done, m_total);

    if (m_done < m_total)
    {
        launchMore();
        return;
    }
    const Result result = m_result;
    m_queue.clear();
    m_next = 0;
    m_total = 0;
    m_done = 0;
    emit finished(result);
}
