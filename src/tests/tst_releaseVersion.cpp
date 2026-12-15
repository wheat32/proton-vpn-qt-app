#include <QtTest/QtTest>
#include "releaseVersion.h"

// ReleaseVersion orders the app's releases for the update check, pre-releases
// included, the way semantic versioning does.

class TstReleaseVersion : public QObject
{
    Q_OBJECT

private:
    static ReleaseVersion parsed(const QString& text)
    {
        const std::optional<ReleaseVersion> version = ReleaseVersion::parse(text);
        if (version.has_value() == false)
        {
            qFatal("Expected \"%s\" to parse", qPrintable(text));
        }
        return *version;
    }

private slots:
    void parse_plainRelease_readsCore()
    {
        const ReleaseVersion version = parsed(QStringLiteral("v1.15.3"));
        QCOMPARE(version.major, 1);
        QCOMPARE(version.minor, 15);
        QCOMPARE(version.patch, 3);
        QCOMPARE(version.isPrerelease(), false);
    }

    void parse_missingPatch_isZero()
    {
        QCOMPARE(parsed(QStringLiteral("1.4")).patch, 0);
    }

    void parse_prerelease_splitsIdentifiers()
    {
        const ReleaseVersion version = parsed(QStringLiteral("1.16.0-Beta.12"));
        QCOMPARE(version.isPrerelease(), true);
        QCOMPARE(version.prerelease.size(), 2);
        QCOMPARE(version.prerelease.at(0).numeric, false);
        QCOMPARE(version.prerelease.at(0).text, QStringLiteral("beta"));
        QCOMPARE(version.prerelease.at(1).numeric, true);
        QCOMPARE(version.prerelease.at(1).number, 12);
    }

    void parse_buildMetadata_isIgnored()
    {
        QVERIFY(parsed(QStringLiteral("1.0.0+build.5")) == parsed(QStringLiteral("1.0.0")));
    }

    void parse_notAVersion_returnsNothing_data()
    {
        QTest::addColumn<QString>("text");

        QTest::newRow("empty") << "";
        QTest::newRow("word") << "nightly";
        QTest::newRow("one segment") << "7";
        QTest::newRow("four segments") << "1.2.3.4";
        QTest::newRow("trailing text") << "1.2.3 final";
        QTest::newRow("empty prerelease") << "1.2.3-";
        QTest::newRow("space in prerelease") << "1.2.3-beta 1";
        QTest::newRow("overflow") << "99999999999.0.0";
    }

    void parse_notAVersion_returnsNothing()
    {
        QFETCH(QString, text);
        QCOMPARE(ReleaseVersion::parse(text).has_value(), false);
    }

    void compare_semanticVersioningOrder_holds()
    {
        const QStringList ascending = {
            QStringLiteral("1.15.0"),
            QStringLiteral("1.16.0-alpha.1"),
            QStringLiteral("1.16.0-alpha.2"),
            QStringLiteral("1.16.0-beta.1"),
            QStringLiteral("1.16.0-rc.1"),
            QStringLiteral("1.16.0"),
        };
        for (qsizetype i = 0; i + 1 < ascending.size(); ++i)
        {
            QVERIFY2(parsed(ascending.at(i)) < parsed(ascending.at(i + 1)), qPrintable(ascending.at(i)));
            QVERIFY(parsed(ascending.at(i + 1)) > parsed(ascending.at(i)));
        }
    }

    void compare_numericPrereleaseParts_compareAsNumbers()
    {
        QVERIFY(parsed(QStringLiteral("1.0.0-alpha.9")) < parsed(QStringLiteral("1.0.0-alpha.10")));
    }

    void compare_textPrereleaseParts_ignoreCase()
    {
        QVERIFY(parsed(QStringLiteral("1.0.0-ALPHA.1")) == parsed(QStringLiteral("1.0.0-alpha.1")));
        QVERIFY(parsed(QStringLiteral("1.0.0-Alpha.1")) < parsed(QStringLiteral("1.0.0-beta.1")));
    }

    void compare_numericPart_sortsBeforeTextPart()
    {
        QVERIFY(parsed(QStringLiteral("1.0.0-1")) < parsed(QStringLiteral("1.0.0-alpha")));
    }

    void compare_shorterPrerelease_sortsBeforeLonger()
    {
        QVERIFY(parsed(QStringLiteral("1.0.0-alpha")) < parsed(QStringLiteral("1.0.0-alpha.1")));
    }

    void compare_releaseOfNextPatch_isAfterReleaseOfThisOne()
    {
        QVERIFY(parsed(QStringLiteral("1.16.0")) < parsed(QStringLiteral("1.16.1-alpha.1")));
    }

    void compare_minorBeyondNine_comparesAsNumber()
    {
        QVERIFY(parsed(QStringLiteral("1.9.0")) < parsed(QStringLiteral("1.10.0")));
    }
};

QTEST_MAIN(TstReleaseVersion)
#include "tst_releaseVersion.moc"
