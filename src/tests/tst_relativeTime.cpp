#include <QtTest/QtTest>
#include "rating/relativeTime.h"

namespace
{
// A Monday at noon, local time.
const QDateTime NOW(QDate(2026, 12, 14), QTime(12, 0));
const QLocale US(QLocale::English, QLocale::UnitedStates);
const QLocale UK(QLocale::English, QLocale::UnitedKingdom);

// Polish-like plurals: 2-4 (but not 12-14) take one form, the rest another.
// Every other phrase comes back in brackets, to show it was looked up.
class PluralTranslator : public QTranslator
{
public:
    QString translate(const char* context, const char* sourceText, const char* /*disambiguation*/,
                      const int n) const override
    {
        if (QLatin1String(context) != QLatin1String("RelativeTime")) return QString();
        if (QLatin1String(sourceText) == QLatin1String("%n minutes ago"))
        {
            const int lastDigit = n % 10;
            const int lastTwo = n % 100;
            const bool few = lastDigit >= 2 && lastDigit <= 4 && (lastTwo < 12 || lastTwo > 14);
            return few == true ? QStringLiteral("%n minuty temu") : QStringLiteral("%n minut temu");
        }
        return QLatin1Char('[') + QString::fromUtf8(sourceText) + QLatin1Char(']');
    }

    bool isEmpty() const override
    {
        return false;
    }
};
} // namespace

class TstRelativeTime : public QObject
{
    Q_OBJECT

private slots:
    void describe_underASecond_isJustNow()
    {
        QCOMPARE(RelativeTime::describe(NOW, NOW, US), QStringLiteral("just now"));
        QCOMPARE(RelativeTime::describe(NOW.addMSecs(-999), NOW, US), QStringLiteral("just now"));
    }

    void describe_inTheFuture_isJustNow()
    {
        QCOMPARE(RelativeTime::describe(NOW.addSecs(90), NOW, US), QStringLiteral("just now"));
    }

    void describe_underAMinute_roundsDownToASecondStep()
    {
        const QList<QPair<int, QString>> cases = {
            {1, QStringLiteral("1 second ago")},   {4, QStringLiteral("1 second ago")},
            {5, QStringLiteral("5 seconds ago")},  {9, QStringLiteral("5 seconds ago")},
            {10, QStringLiteral("10 seconds ago")}, {14, QStringLiteral("10 seconds ago")},
            {15, QStringLiteral("15 seconds ago")}, {29, QStringLiteral("15 seconds ago")},
            {30, QStringLiteral("30 seconds ago")}, {44, QStringLiteral("30 seconds ago")},
            {45, QStringLiteral("45 seconds ago")}, {59, QStringLiteral("45 seconds ago")},
        };
        for (const auto& [seconds, expected] : cases)
        {
            QCOMPARE(RelativeTime::describe(NOW.addSecs(-seconds), NOW, US), expected);
        }
    }

    void describe_underAnHour_countsMinutes()
    {
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-60), NOW, US), QStringLiteral("1 minute ago"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-10 * 60), NOW, US), QStringLiteral("10 minutes ago"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-(60 * 60 - 1)), NOW, US), QStringLiteral("59 minutes ago"));
    }

    void describe_earlierToday_countsHours()
    {
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-60 * 60), NOW, US), QStringLiteral("1 hour ago"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-5 * 60 * 60 - 59), NOW, US), QStringLiteral("5 hours ago"));
    }

    void describe_minutesAcrossMidnight_stillCountsMinutes()
    {
        const QDateTime justAfterMidnight(QDate(2026, 12, 14), QTime(0, 30));
        QCOMPARE(RelativeTime::describe(justAfterMidnight.addSecs(-40 * 60), justAfterMidnight, US),
                 QStringLiteral("40 minutes ago"));
    }

    void describe_yesterday_givesTheTimeInTheLocalesFormat()
    {
        const QDateTime yesterday(QDate(2026, 12, 13), QTime(17, 30));
        QCOMPARE(RelativeTime::describe(yesterday, NOW, US),
                 QStringLiteral("yesterday at ") + US.toString(QTime(17, 30), QLocale::ShortFormat));
        QVERIFY(RelativeTime::describe(yesterday, NOW, US).contains(QStringLiteral("PM")));
        QCOMPARE(RelativeTime::describe(yesterday, NOW, UK), QStringLiteral("yesterday at 17:30"));
    }

    void describe_yesterdayOnlyHoursAgo_isStillYesterday()
    {
        const QDateTime oneAm(QDate(2026, 12, 14), QTime(1, 0));
        QCOMPARE(RelativeTime::describe(QDateTime(QDate(2026, 12, 13), QTime(22, 0)), oneAm, UK),
                 QStringLiteral("yesterday at 22:00"));
    }

    void describe_earlierThisWeek_namesTheDay()
    {
        QCOMPARE(RelativeTime::describe(QDateTime(QDate(2026, 12, 11), QTime(9, 15)), NOW, UK),
                 QStringLiteral("Friday at 09:15"));
        QCOMPARE(RelativeTime::describe(QDateTime(QDate(2026, 12, 8), QTime(9, 15)), NOW, UK),
                 QStringLiteral("Tuesday at 09:15"));
    }

    void describe_aWeekOrMoreAgo_givesTheDate()
    {
        const QDateTime weekAgo(QDate(2026, 12, 7), QTime(9, 15));
        QCOMPARE(RelativeTime::describe(weekAgo, NOW, UK), UK.toString(weekAgo, QLocale::ShortFormat));
    }

    void describe_utcTime_isReadInLocalTime()
    {
        const QDateTime fiveMinutesAgo = NOW.addSecs(-5 * 60);
        QCOMPARE(RelativeTime::describe(fiveMinutesAgo.toUTC(), NOW, US), QStringLiteral("5 minutes ago"));
    }

    void exact_givesTheLongDateAndTime()
    {
        const QDateTime when(QDate(2026, 12, 13), QTime(17, 30));
        QCOMPARE(RelativeTime::exact(when, US), US.toString(when, QLocale::LongFormat));
        QCOMPARE(RelativeTime::exact(when.toUTC(), US), US.toString(when, QLocale::LongFormat));
    }

    void describe_withATranslator_translatesEveryPhrase()
    {
        PluralTranslator translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const QScopeGuard uninstall([&translator]() { QCoreApplication::removeTranslator(&translator); });

        QCOMPARE(RelativeTime::describe(NOW, NOW, US), QStringLiteral("[just now]"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-2), NOW, US), QStringLiteral("[1 second ago]"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-37), NOW, US), QStringLiteral("[30 seconds ago]"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-60), NOW, US), QStringLiteral("[1 minute ago]"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-60 * 60), NOW, US), QStringLiteral("[1 hour ago]"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-3 * 60 * 60), NOW, US), QStringLiteral("[3 hours ago]"));
        const QTime evening(17, 30);
        QCOMPARE(RelativeTime::describe(QDateTime(NOW.date().addDays(-1), evening), NOW, US),
                 QStringLiteral("[yesterday at %1]").arg(US.toString(evening, QLocale::ShortFormat)));
    }

    void describe_withATranslator_usesItsPluralForms()
    {
        PluralTranslator translator;
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const QScopeGuard uninstall([&translator]() { QCoreApplication::removeTranslator(&translator); });

        QCOMPARE(RelativeTime::describe(NOW.addSecs(-3 * 60), NOW, US), QStringLiteral("3 minuty temu"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-5 * 60), NOW, US), QStringLiteral("5 minut temu"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-12 * 60), NOW, US), QStringLiteral("12 minut temu"));
        QCOMPARE(RelativeTime::describe(NOW.addSecs(-22 * 60), NOW, US), QStringLiteral("22 minuty temu"));
    }
};

QTEST_MAIN(TstRelativeTime)
#include "tst_relativeTime.moc"
