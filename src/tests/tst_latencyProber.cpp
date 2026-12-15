#include <QtTest/QtTest>
#include <QTcpServer>
#include "rating/latencyProber.h"

// Against a server on this machine: no outside network is used.
class TstLatencyProber : public QObject
{
    Q_OBJECT

private:
    static constexpr int FINISH_TIMEOUT_MS = 5000;
    static constexpr int QUIET_WAIT_MS = 300;

    static ProbeSettings settings(const int tries)
    {
        return {.concurrency = 2, .tries = tries, .timeoutMs = 1000};
    }

private slots:
    void answeringServer_givesASampleForEveryTry()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        LatencyProber prober;
        QSignalSpy progress(&prober, &LatencyProber::progress);
        QSignalSpy finished(&prober, &LatencyProber::finished);

        prober.start({QStringLiteral("127.0.0.1")}, settings(3), server.serverPort());
        QVERIFY(prober.running());
        QVERIFY(finished.wait(FINISH_TIMEOUT_MS));

        const LatencyProber::Result result = finished.first().first().value<LatencyProber::Result>();
        QCOMPARE(result.tries, 3);
        QCOMPARE(result.lost, 0);
        QCOMPARE(result.samples.value(QStringLiteral("127.0.0.1")).size(), 3);
        QCOMPARE(progress.count(), 3);
        QCOMPARE(progress.last().at(0).toInt(), 3);
        QCOMPARE(progress.last().at(1).toInt(), 3);
        QCOMPARE(prober.running(), false);
    }

    void closedPort_losesEveryTryButListsTheAddress()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const quint16 port = server.serverPort();
        server.close();

        LatencyProber prober;
        QSignalSpy finished(&prober, &LatencyProber::finished);
        prober.start({QStringLiteral("127.0.0.1")}, settings(2), port);
        QVERIFY(finished.wait(FINISH_TIMEOUT_MS));

        const LatencyProber::Result result = finished.first().first().value<LatencyProber::Result>();
        QCOMPARE(result.tries, 2);
        QCOMPARE(result.lost, 2);
        QVERIFY(result.samples.contains(QStringLiteral("127.0.0.1")));
        QVERIFY(result.samples.value(QStringLiteral("127.0.0.1")).isEmpty());
    }

    void severalAddresses_eachGetsItsTries()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::AnyIPv4));
        LatencyProber prober;
        QSignalSpy finished(&prober, &LatencyProber::finished);
        // The whole of 127/8 is this machine.
        const QStringList addresses{QStringLiteral("127.0.0.1"), QStringLiteral("127.0.0.2"),
                                    QStringLiteral("127.0.0.3")};
        prober.start(addresses, settings(2), server.serverPort());
        QVERIFY(finished.wait(FINISH_TIMEOUT_MS));

        const LatencyProber::Result result = finished.first().first().value<LatencyProber::Result>();
        QCOMPARE(result.tries, 6);
        QCOMPARE(result.lost, 0);
        for (const QString& address : addresses)
        {
            QCOMPARE(result.samples.value(address).size(), 2);
        }
    }

    void noAddresses_finishesAtOnce()
    {
        LatencyProber prober;
        QSignalSpy finished(&prober, &LatencyProber::finished);
        prober.start({}, settings(3));
        QCOMPARE(finished.count(), 1);
        QCOMPARE(finished.first().first().value<LatencyProber::Result>().tries, 0);
    }

    void cancel_reportsNothing()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        LatencyProber prober;
        QSignalSpy finished(&prober, &LatencyProber::finished);
        prober.start({QStringLiteral("127.0.0.1")}, settings(3), server.serverPort());
        prober.cancel();
        QCOMPARE(prober.running(), false);
        QTest::qWait(QUIET_WAIT_MS);
        QCOMPARE(finished.count(), 0);
    }
};

QTEST_MAIN(TstLatencyProber)
#include "tst_latencyProber.moc"
