#include "relativeTime.h"

#include <QCoreApplication>

namespace
{
constexpr qint64 SECONDS_PER_MINUTE = 60;
constexpr qint64 SECONDS_PER_HOUR   = 60 * SECONDS_PER_MINUTE;
// Under this, "just now" instead of a count of seconds.
constexpr qint64 JUST_NOW_SECONDS = 5;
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
    if (seconds < JUST_NOW_SECONDS)
    {
        return QCoreApplication::translate("RelativeTime", "just now");
    }
    if (seconds < SECONDS_PER_MINUTE)
    {
        return QCoreApplication::translate("RelativeTime", "%n seconds ago", nullptr, static_cast<int>(seconds));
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
