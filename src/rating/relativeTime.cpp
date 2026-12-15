#include "relativeTime.h"

#include <QCoreApplication>
#include <array>

namespace
{
constexpr qint64 SECONDS_PER_MINUTE = 60;
constexpr qint64 SECONDS_PER_HOUR   = 60 * SECONDS_PER_MINUTE;
// Under a minute, the time is rounded down to one of these, so it does not tick every second.
constexpr std::array<qint64, 6> SECOND_STEPS = {1, 5, 10, 15, 30, 45};
// Days back that are named by their weekday; a week ago would repeat today's.
constexpr qint64 LAST_WEEKDAY_DAYS = 6;
} // namespace

namespace RelativeTime
{
QString describe(const QDateTime& when, const QDateTime& now, const QLocale& locale)
{
    const QDateTime localWhen = when.toLocalTime();
    const QDateTime localNow  = now.toLocalTime();
    const qint64 seconds = localWhen.secsTo(localNow);
    if (seconds < SECOND_STEPS.front())
    {
        return QCoreApplication::translate("RelativeTime", "just now");
    }
    if (seconds < SECONDS_PER_MINUTE)
    {
        int step = 0;
        for (const qint64 candidate : SECOND_STEPS)
        {
            if (candidate > seconds) break;
            step = static_cast<int>(candidate);
        }
        // The one second on its own: the untranslated %n string is English's plural.
        return step == 1 ? QCoreApplication::translate("RelativeTime", "1 second ago")
                         : QCoreApplication::translate("RelativeTime", "%n seconds ago", nullptr, step);
    }
    if (seconds < SECONDS_PER_HOUR)
    {
        // The one minute on its own: the untranslated %n string is English's plural.
        const int minutes = static_cast<int>(seconds / SECONDS_PER_MINUTE);
        return minutes == 1 ? QCoreApplication::translate("RelativeTime", "1 minute ago")
                            : QCoreApplication::translate("RelativeTime", "%n minutes ago", nullptr, minutes);
    }

    const qint64 days = localWhen.date().daysTo(localNow.date());
    const QString time = locale.toString(localWhen.time(), QLocale::ShortFormat);
    if (days == 0)
    {
        const int hours = static_cast<int>(seconds / SECONDS_PER_HOUR);
        return hours == 1 ? QCoreApplication::translate("RelativeTime", "1 hour ago")
                          : QCoreApplication::translate("RelativeTime", "%n hours ago", nullptr, hours);
    }
    if (days == 1)
    {
        return QCoreApplication::translate("RelativeTime", "yesterday at %1").arg(time);
    }
    if (days <= LAST_WEEKDAY_DAYS)
    {
        // "Monday at 5:30 PM"
        return QCoreApplication::translate("RelativeTime", "%1 at %2")
            .arg(locale.dayName(localWhen.date().dayOfWeek()), time);
    }
    return locale.toString(localWhen, QLocale::ShortFormat);
}

QString exact(const QDateTime& when, const QLocale& locale)
{
    return locale.toString(when.toLocalTime(), QLocale::LongFormat);
}
} // namespace RelativeTime
