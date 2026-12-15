#include <QtTest/QtTest>
#include "rating/locationSort.h"

namespace
{
QList<LocationSort::Row> sampleRows()
{
    return {
        {.name = QStringLiteral("Chicago"),  .latency = 30.0,         .download = 150.0,        .index = 0},
        {.name = QStringLiteral("Atlanta"),  .latency = std::nullopt, .download = 90.0,         .index = 1},
        {.name = QStringLiteral("Boston"),   .latency = 20.0,         .download = std::nullopt, .index = 2},
        {.name = QStringLiteral("Denver"),   .latency = 20.0,         .download = 150.0,        .index = 3},
    };
}

QList<int> order(const QList<LocationSort::Row>& rows)
{
    QList<int> indexes;
    for (const LocationSort::Row& row : rows)
    {
        indexes << row.index;
    }
    return indexes;
}
} // namespace

class TstLocationSort : public QObject
{
    Q_OBJECT

private slots:
    void sort_byName_eitherWay()
    {
        QList<LocationSort::Row> rows = sampleRows();
        LocationSort::sort(rows, LocationSort::Key::Name, Qt::AscendingOrder);
        QCOMPARE(order(rows), QList<int>({1, 2, 0, 3}));
        LocationSort::sort(rows, LocationSort::Key::Name, Qt::DescendingOrder);
        QCOMPARE(order(rows), QList<int>({3, 0, 2, 1}));
    }

    void sort_byLatency_tiesByNameAndUnmeasuredLast()
    {
        QList<LocationSort::Row> rows = sampleRows();
        LocationSort::sort(rows, LocationSort::Key::Latency, Qt::AscendingOrder);
        QCOMPARE(order(rows), QList<int>({2, 3, 0, 1}));
    }

    void sort_byLatencyDescending_keepsUnmeasuredLast()
    {
        QList<LocationSort::Row> rows = sampleRows();
        LocationSort::sort(rows, LocationSort::Key::Latency, Qt::DescendingOrder);
        QCOMPARE(order(rows), QList<int>({0, 2, 3, 1}));
    }

    void sort_byDownload_eitherWayWithUnmeasuredLast()
    {
        QList<LocationSort::Row> rows = sampleRows();
        LocationSort::sort(rows, LocationSort::Key::Download, Qt::DescendingOrder);
        QCOMPARE(order(rows), QList<int>({0, 3, 1, 2}));
        LocationSort::sort(rows, LocationSort::Key::Download, Qt::AscendingOrder);
        QCOMPARE(order(rows), QList<int>({1, 0, 3, 2}));
    }

    void firstOrder_isTheBestFirst()
    {
        QCOMPARE(LocationSort::firstOrder(LocationSort::Key::Name), Qt::AscendingOrder);
        QCOMPARE(LocationSort::firstOrder(LocationSort::Key::Latency), Qt::AscendingOrder);
        QCOMPARE(LocationSort::firstOrder(LocationSort::Key::Download), Qt::DescendingOrder);
    }
};

QTEST_MAIN(TstLocationSort)
#include "tst_locationSort.moc"
