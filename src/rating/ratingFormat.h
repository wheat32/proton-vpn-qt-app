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
constexpr qint64 SECONDS_PER_MINUTE = 60;
constexpr qint64 SECONDS_PER_HOUR = 60 * SECONDS_PER_MINUTE;
// Below this, a duration is given in minutes ("about 94 minutes").
constexpr qint64 MINUTES_BELOW_SECONDS = 2 * SECONDS_PER_HOUR;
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

// How long something takes, roughly: "less than a minute", "about 94 minutes",
// "about 13 hours".
inline QString roughDuration(const qint64 seconds)
{
    if (seconds < Detail::SECONDS_PER_MINUTE)
    {
        return QCoreApplication::translate("RatingFormat", "less than a minute");
    }
    if (seconds < Detail::MINUTES_BELOW_SECONDS)
    {
        const int minutes = static_cast<int>(std::lround(static_cast<double>(seconds) / Detail::SECONDS_PER_MINUTE));
        // The one minute on its own: the untranslated %n string is English's plural.
        return minutes == 1 ? QCoreApplication::translate("RatingFormat", "about 1 minute")
                            : QCoreApplication::translate("RatingFormat", "about %n minutes", nullptr, minutes);
    }
    const int hours = static_cast<int>(std::lround(static_cast<double>(seconds) / Detail::SECONDS_PER_HOUR));
    return QCoreApplication::translate("RatingFormat", "about %n hours", nullptr, hours);
}

// A table cell with nothing measured.
inline QString none()
{
    return QStringLiteral("—");
}
} // namespace RatingFormat
