#pragma once

// relativeTime.h
// When a measurement was taken, in words: "5 seconds ago", "10 minutes ago",
// "yesterday at 5:30 PM" (or 17:30, as the locale writes the time), the day
// of the week for up to a week, then the date.

#include <QDateTime>
#include <QLocale>
#include <QString>

namespace RelativeTime
{
// `when` as seen from `now`, both read in local time. A time after `now`
// (the clock was set back) reads as "just now".
QString describe(const QDateTime& when, const QDateTime& now, const QLocale& locale = QLocale());

// The full date and time, for a tooltip.
QString exact(const QDateTime& when, const QLocale& locale = QLocale());
} // namespace RelativeTime
