#pragma once

// locationSort.h
// The order of the Countries page's city columns: by name, latency or
// download speed, either way. A row with nothing measured for the column goes
// last whichever way it is sorted, and rows that tie go by name.

#include <QList>
#include <QString>
#include <algorithm>
#include <optional>

namespace LocationSort
{
enum class Key
{
    Name,
    Latency,
    Download
};

struct Row
{
    QString name;
    std::optional<double> latency;   // ms
    std::optional<double> download;  // Mbps
    int index = 0;                   // the caller's, to find the row again
};

// The way a column sorts when first clicked: the best first.
inline Qt::SortOrder firstOrder(const Key key)
{
    return key == Key::Download ? Qt::DescendingOrder : Qt::AscendingOrder;
}

inline void sort(QList<Row>& rows, const Key key, const Qt::SortOrder order)
{
    const bool ascending = order == Qt::AscendingOrder;
    std::stable_sort(rows.begin(), rows.end(), [key, ascending](const Row& a, const Row& b)
    {
        const int byName = QString::localeAwareCompare(a.name, b.name);
        if (key == Key::Name)
        {
            return ascending == true ? byName < 0 : byName > 0;
        }
        const std::optional<double>& valueA = key == Key::Latency ? a.latency : a.download;
        const std::optional<double>& valueB = key == Key::Latency ? b.latency : b.download;
        if (valueA.has_value() != valueB.has_value())
        {
            return valueA.has_value();
        }
        if (valueA.has_value() == true && *valueA != *valueB)
        {
            return ascending == true ? *valueA < *valueB : *valueA > *valueB;
        }
        return byName < 0;
    });
}
} // namespace LocationSort
