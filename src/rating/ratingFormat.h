#pragma once

// ratingFormat.h
// How latency and download speed read on screen.

#include <QCoreApplication>
#include <QLocale>
#include <QString>
#include <cmath>

namespace RatingFormat
{
namespace Detail
{
// Speeds below this get a decimal place: 8.4 Mbps, but 184 Mbps.
constexpr double DECIMAL_BELOW_MBPS = 10.0;
constexpr int SPEED_DECIMALS = 1;
} // namespace Detail

// "44 ms"
inline QString latency(const double ms, const QLocale& locale = QLocale())
{
    return QCoreApplication::translate("RatingFormat", "%1 ms").arg(locale.toString(std::lround(ms)));
}

// "184 Mbps", "8.4 Mbps"
inline QString download(const double mbps, const QLocale& locale = QLocale())
{
    const QString number = mbps < Detail::DECIMAL_BELOW_MBPS
        ? locale.toString(mbps, 'f', Detail::SPEED_DECIMALS)
        : locale.toString(std::lround(mbps));
    return QCoreApplication::translate("RatingFormat", "%1 Mbps").arg(number);
}

// A table cell with nothing measured.
inline QString none()
{
    return QStringLiteral("—");
}
} // namespace RatingFormat
