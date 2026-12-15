#include <QtTest/QtTest>
#include <QJsonDocument>
#include <QJsonObject>
#include "appVersion.h"
#include "releaseVersion.h"

// AppVersion::parse() reads version.json, which every version shown or
// compared in the app comes from.

class TstAppVersion : public QObject
{
    Q_OBJECT

private slots:
    void parse_fullFile_readsEveryField()
    {
        const AppVersion::Info info = AppVersion::parse(
            R"({"app_version": "1.13.1", "prerelease_version": "beta.2",
                "cli_version_tested_min": "1.0.0", "cli_version_tested_max": "1.1.0"})");

        QCOMPARE(info.appVersion, QStringLiteral("1.13.1"));
        QCOMPARE(info.prereleaseVersion, QStringLiteral("beta.2"));
        QCOMPARE(info.cliTestedMin, QStringLiteral("1.0.0"));
        QCOMPARE(info.cliTestedMax, QStringLiteral("1.1.0"));
    }

    void parse_emptyPrerelease_isNormalRelease()
    {
        const AppVersion::Info info =
            AppVersion::parse(R"({"app_version": "1.15.0", "prerelease_version": ""})");

        QCOMPARE(info.isPrerelease(), false);
        QCOMPARE(info.fullVersion(), QStringLiteral("1.15.0"));
    }

    void parse_prereleaseSet_joinsFullVersionWithHyphen()
    {
        const AppVersion::Info info =
            AppVersion::parse(R"({"app_version": "1.16.0", "prerelease_version": " beta.1 "})");

        QCOMPARE(info.prereleaseVersion, QStringLiteral("beta.1"));
        QCOMPARE(info.isPrerelease(), true);
        QCOMPARE(info.fullVersion(), QStringLiteral("1.16.0-beta.1"));
    }

    void parse_missingKeys_leavesFieldsEmpty()
    {
        const AppVersion::Info info = AppVersion::parse(R"({"app_version": "2.0.0"})");

        QCOMPARE(info.appVersion, QStringLiteral("2.0.0"));
        QVERIFY(info.cliTestedMin.isEmpty());
        QVERIFY(info.cliTestedMax.isEmpty());
        QCOMPARE(info.isPrerelease(), false);
        QCOMPARE(info.fullVersion(), QStringLiteral("2.0.0"));
    }

    void parse_invalidJson_givesEmptyInfo()
    {
        const AppVersion::Info info = AppVersion::parse("not json");

        QVERIFY(info.appVersion.isEmpty());
        QCOMPARE(info.isPrerelease(), false);
        QVERIFY(info.fullVersion().isEmpty());
    }

    void fullVersion_prereleaseWithoutAppVersion_isEmpty()
    {
        const AppVersion::Info info = AppVersion::parse(R"({"prerelease_version": "beta.2"})");

        QVERIFY(info.fullVersion().isEmpty());
    }

    void embedded_matchesTheProjectsVersionFile()
    {
        // The test embeds the real version.json, so a key renamed there
        // without updating the reader fails here.
        const AppVersion::Info& info = AppVersion::embedded();

        QVERIFY(info.appVersion.isEmpty() == false);
        QVERIFY(info.cliTestedMin.isEmpty() == false);
        QVERIFY(info.cliTestedMax.isEmpty() == false);

        // Empty for a normal release, but always there, so it is not forgotten.
        QFile file(QStringLiteral(":/version.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        QVERIFY(root.value(QStringLiteral("prerelease_version")).isString());
    }

    void embedded_fullVersion_isReadableByTheUpdateCheck()
    {
        // A version the update check cannot read is never offered anything
        // (see releaseFeed.h), so a mistyped prerelease_version fails here.
        const AppVersion::Info& info = AppVersion::embedded();
        const std::optional<ReleaseVersion> version = ReleaseVersion::parse(info.fullVersion());

        QVERIFY2(version.has_value(), qPrintable(info.fullVersion()));
        QCOMPARE(version->isPrerelease(), info.isPrerelease());
    }
};

QTEST_MAIN(TstAppVersion)
#include "tst_appVersion.moc"
