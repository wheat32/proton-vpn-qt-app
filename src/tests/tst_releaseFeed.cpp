#include <QtTest/QtTest>
#include <QJsonDocument>
#include "releaseFeed.h"

// ReleaseFeed decides which release the update check offers: normal releases
// to someone on a normal release, anything newer to someone on a pre-release.

class TstReleaseFeed : public QObject
{
    Q_OBJECT

private:
    using Found = std::optional<ReleaseFeed::NewRelease>;

    static QJsonArray feed()
    {
        return QJsonDocument::fromJson("[\n"
            "{\"tag_name\": \"v1.17.0-beta.1\", \"prerelease\": true,  \"draft\": false, \"html_url\": \"https://example.test/b1\"},\n"
            "{\"tag_name\": \"v1.16.0\",        \"prerelease\": false, \"draft\": false, \"html_url\": \"https://example.test/1160\"},\n"
            "{\"tag_name\": \"v1.99.0\",        \"prerelease\": false, \"draft\": true,  \"html_url\": \"https://example.test/draft\"},\n"
            "{\"tag_name\": \"v1.15.0\",        \"prerelease\": false, \"draft\": false, \"html_url\": \"https://example.test/1150\"},\n"
            "{\"tag_name\": \"nightly\",        \"prerelease\": false, \"draft\": false},\n"
            "\"not an object\"\n"
            "]").array();
    }

    static const QString FALLBACK;

private slots:
    void findNewerRelease_onRelease_ignoresPrereleases()
    {
        const Found found = ReleaseFeed::findNewerRelease(QStringLiteral("1.15.0"), feed(), FALLBACK);
        QVERIFY(found.has_value());
        QCOMPARE(found->version, QStringLiteral("1.16.0"));
        QCOMPARE(found->url, QStringLiteral("https://example.test/1160"));
        QCOMPARE(found->isPrerelease, false);
    }

    void findNewerRelease_onNewestRelease_skipsNewerPrerelease()
    {
        QCOMPARE(ReleaseFeed::findNewerRelease(QStringLiteral("1.16.0"), feed(), FALLBACK).has_value(), false);
    }

    void findNewerRelease_onPrerelease_includesPrereleases()
    {
        const Found found = ReleaseFeed::findNewerRelease(QStringLiteral("1.16.0-alpha.1"), feed(), FALLBACK);
        QVERIFY(found.has_value());
        QCOMPARE(found->version, QStringLiteral("1.17.0-beta.1"));
        QCOMPARE(found->isPrerelease, true);
    }

    void findNewerRelease_onPrerelease_findsItsOwnRelease()
    {
        const QJsonArray releases = QJsonDocument::fromJson(
            "[{\"tag_name\": \"v1.16.0\", \"prerelease\": false, \"draft\": false, \"html_url\": \"u\"}]").array();
        const Found found = ReleaseFeed::findNewerRelease(QStringLiteral("1.16.0-beta.3"), releases, FALLBACK);
        QVERIFY(found.has_value());
        QCOMPARE(found->version, QStringLiteral("1.16.0"));
        QCOMPARE(found->isPrerelease, false);
    }

    void findNewerRelease_onNewestPrerelease_findsNothing()
    {
        QCOMPARE(ReleaseFeed::findNewerRelease(QStringLiteral("1.17.0-beta.1"), feed(), FALLBACK).has_value(),
                 false);
    }

    void findNewerRelease_drafts_areSkipped()
    {
        const Found found = ReleaseFeed::findNewerRelease(QStringLiteral("1.17.0"), feed(), FALLBACK);
        QCOMPARE(found.has_value(), false);
    }

    void findNewerRelease_unparseableCurrentVersion_findsNothing()
    {
        QCOMPARE(ReleaseFeed::findNewerRelease(QStringLiteral("unknown"), feed(), FALLBACK).has_value(), false);
    }

    void findNewerRelease_missingUrl_usesFallback()
    {
        const QJsonArray releases = QJsonDocument::fromJson(
            "[{\"tag_name\": \"v5.0.0\", \"prerelease\": false, \"draft\": false}]").array();
        const Found found = ReleaseFeed::findNewerRelease(QStringLiteral("1.15.0"), releases, FALLBACK);
        QVERIFY(found.has_value());
        QCOMPARE(found->url, FALLBACK);
    }

    void findNewerRelease_emptyFeed_findsNothing()
    {
        QCOMPARE(ReleaseFeed::findNewerRelease(QStringLiteral("1.15.0"), QJsonArray(), FALLBACK).has_value(), false);
    }
};

const QString TstReleaseFeed::FALLBACK = QStringLiteral("https://example.test/releases");

QTEST_MAIN(TstReleaseFeed)
#include "tst_releaseFeed.moc"
