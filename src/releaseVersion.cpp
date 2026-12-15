#include "releaseVersion.h"

#include <QRegularExpression>

namespace
{
// Capture groups of versionPattern().
constexpr int GROUP_MAJOR = 1;
constexpr int GROUP_MINOR = 2;
constexpr int GROUP_PATCH = 3;
constexpr int GROUP_PRERELEASE = 4;

const QRegularExpression& versionPattern()
{
    static const QRegularExpression pattern(QStringLiteral(
        R"(^v?(\d+)\.(\d+)(?:\.(\d+))?(?:-([0-9A-Za-z.-]+))?(?:\+[0-9A-Za-z.-]+)?$)"));
    return pattern;
}

bool isAllDigits(const QString& text)
{
    if (text.isEmpty() == true) return false;
    for (const QChar c : text)
    {
        if (c.isDigit() == false) return false;
    }
    return true;
}

std::strong_ordering compareIdentifiers(const ReleaseVersion::Identifier& a,
                                        const ReleaseVersion::Identifier& b)
{
    if (a.numeric != b.numeric)
    {
        // A number sorts before text.
        return a.numeric == true ? std::strong_ordering::less : std::strong_ordering::greater;
    }
    if (a.numeric == true)
    {
        return a.number <=> b.number;
    }
    const int order = a.text.compare(b.text);
    if (order < 0)
    {
        return std::strong_ordering::less;
    }
    if (order > 0)
    {
        return std::strong_ordering::greater;
    }
    return std::strong_ordering::equal;
}
} // namespace

std::optional<ReleaseVersion> ReleaseVersion::parse(const QString& text)
{
    const QRegularExpressionMatch match = versionPattern().match(text.trimmed());
    if (match.hasMatch() == false) return std::nullopt;

    bool majorOk = false;
    bool minorOk = false;
    bool patchOk = true;
    ReleaseVersion version;
    version.major = match.captured(GROUP_MAJOR).toInt(&majorOk);
    version.minor = match.captured(GROUP_MINOR).toInt(&minorOk);
    if (match.captured(GROUP_PATCH).isEmpty() == false)
    {
        version.patch = match.captured(GROUP_PATCH).toInt(&patchOk);
    }
    if (majorOk == false || minorOk == false || patchOk == false) return std::nullopt;

    const QString prereleaseText = match.captured(GROUP_PRERELEASE);
    if (prereleaseText.isEmpty() == false)
    {
        for (const QString& part : prereleaseText.split(QLatin1Char('.')))
        {
            Identifier identifier;
            bool numberOk = false;
            const qint64 number = part.toLongLong(&numberOk);
            if (isAllDigits(part) == true && numberOk == true)
            {
                identifier.numeric = true;
                identifier.number = number;
            }
            else
            {
                identifier.text = part.toLower();
            }
            version.prerelease.append(identifier);
        }
    }
    return version;
}

std::strong_ordering operator<=>(const ReleaseVersion& a, const ReleaseVersion& b)
{
    if (a.major != b.major)
    {
        return a.major <=> b.major;
    }
    if (a.minor != b.minor)
    {
        return a.minor <=> b.minor;
    }
    if (a.patch != b.patch)
    {
        return a.patch <=> b.patch;
    }
    if (a.isPrerelease() != b.isPrerelease())
    {
        // A release comes after all of its pre-releases.
        return a.isPrerelease() == true ? std::strong_ordering::less : std::strong_ordering::greater;
    }

    const qsizetype shared = qMin(a.prerelease.size(), b.prerelease.size());
    for (qsizetype i = 0; i < shared; ++i)
    {
        const std::strong_ordering order = compareIdentifiers(a.prerelease.at(i), b.prerelease.at(i));
        if (order != std::strong_ordering::equal)
        {
            return order;
        }
    }
    return a.prerelease.size() <=> b.prerelease.size();
}

bool operator==(const ReleaseVersion& a, const ReleaseVersion& b)
{
    return (a <=> b) == std::strong_ordering::equal;
}
