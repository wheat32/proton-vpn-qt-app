#include "releaseFeed.h"

#include "releaseVersion.h"

#include <QJsonObject>

namespace ReleaseFeed
{
std::optional<NewRelease> findNewerRelease(const QString& currentVersion, const QJsonArray& releases,
                                           const QString& fallbackUrl)
{
    const std::optional<ReleaseVersion> current = ReleaseVersion::parse(currentVersion);
    if (current.has_value() == false) return std::nullopt;

    const bool includePrereleases = current->isPrerelease();
    std::optional<ReleaseVersion> newestVersion;
    std::optional<NewRelease> newest;

    for (const QJsonValue& value : releases)
    {
        if (value.isObject() == false) continue;
        const QJsonObject release = value.toObject();
        if (release.value(QStringLiteral("draft")).toBool(false) == true) continue;

        const bool isPrerelease = release.value(QStringLiteral("prerelease")).toBool(false);
        if (isPrerelease == true && includePrereleases == false) continue;

        const QString tag = release.value(QStringLiteral("tag_name")).toString();
        const std::optional<ReleaseVersion> version = ReleaseVersion::parse(tag);
        if (version.has_value() == false) continue;
        if (*version <= *current) continue;
        if (newestVersion.has_value() == true && *version <= *newestVersion) continue;

        NewRelease found;
        found.version = tag.startsWith(QLatin1Char('v')) == true ? tag.mid(1) : tag;
        found.url = release.value(QStringLiteral("html_url")).toString(fallbackUrl);
        if (found.url.isEmpty() == true)
        {
            found.url = fallbackUrl;
        }
        found.isPrerelease = isPrerelease;
        newestVersion = version;
        newest = found;
    }
    return newest;
}
} // namespace ReleaseFeed
