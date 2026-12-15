#pragma once

// releaseVersion.h
// The version of an app release, ordered the way semantic versioning orders
// them:
//   1.15.0 < 1.16.0-alpha.1 < 1.16.0-alpha.2 < 1.16.0-beta.1 < 1.16.0
// Used to tell whether a release on GitHub is newer than this build (see
// releaseFeed.h). QVersionNumber cannot: it stops at the "-" and takes a
// pre-release for its release.

#include <QList>
#include <QString>

#include <compare>
#include <optional>

struct ReleaseVersion
{
    // One dot-separated part of the pre-release label: "beta" or "1".
    struct Identifier
    {
        bool numeric = false;
        qint64 number = 0; // when numeric
        QString text;      // lowercase, when not numeric
    };

    int major = 0;
    int minor = 0;
    int patch = 0;
    QList<Identifier> prerelease; // empty for a normal release

    [[nodiscard]] bool isPrerelease() const { return prerelease.isEmpty() == false; }

    // Reads "1.16.0", "v1.16.0-beta.1" or "1.16" (patch 0). Build metadata
    // after a "+" is accepted and ignored. Nothing when the text is not a
    // version.
    static std::optional<ReleaseVersion> parse(const QString& text);
};

// Numeric pre-release parts compare as numbers and sort before text parts,
// text parts compare without regard to case, and a release sorts after all of
// its pre-releases.
std::strong_ordering operator<=>(const ReleaseVersion& a, const ReleaseVersion& b);
bool operator==(const ReleaseVersion& a, const ReleaseVersion& b);
