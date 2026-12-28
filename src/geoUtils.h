#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QRectF>
#include <QSize>
#include <QString>

class QPainter;

// ---------------------------------------------------------------------------
// GeoUtils - shared utilities for country detection and flag icon loading.
// These are free functions in a namespace so any page can use them without
// coupling to a specific widget class.
// ---------------------------------------------------------------------------
namespace GeoUtils
{
    // Detect the user's country via system timezone then locale territory.
    // Returns the 2-letter uppercase code Proton VPN uses for it (e.g. "US",
    // "DE", and "UK" rather than "GB": see protonCountryCode()), or an empty
    // string if detection fails.
    QString detectUserCountry();

    // The code Proton VPN uses for the country with ISO 3166-1 alpha-2 code
    // `isoCode`. They are the same but for the United Kingdom, which Proton
    // calls "UK": the CLI rejects "GB" as an invalid country code, and its
    // server list names the country "UK". Any other code is returned as given.
    QString protonCountryCode(const QString& isoCode);

    // Convert a 2-letter country code to its name in the app's language
    // (e.g. "US" -> "United States").  Returns the code itself if unknown.
    QString countryCodeToName(const QString& code);

    // The country's name to show: in the app's language for a code it knows,
    // else `fallback`, the CLI's own (English) name, else the code.
    QString countryName(const QString& code, const QString& fallback);

    // Full name of a US state from its two-letter code ("NJ" -> "New Jersey").
    // Returns an empty string for an unknown code.
    QString usStateName(const QString& stateCode);

    // Full state name for a Proton VPN city, or an empty string when the city
    // is unknown or the country is not the US.  The CLI reports only a city
    // name, so US cities are resolved through a lookup table.
    QString regionForCity(const QString& countryCode, const QString& city);

    // "Secaucus" -> "Secaucus, New Jersey" for known US cities.  Any other
    // country - or an unknown US city - is returned unchanged, so callers can
    // use this for every country without special-casing.
    QString cityWithRegion(const QString& countryCode, const QString& city);

    // Inserts the US state into every Proton server string found in `text`:
    //   "Connected to US-NJ#203 in Secaucus, United States."
    //     -> "Connected to US-NJ#203 in Secaucus, New Jersey, United States."
    // The state comes from the server code when it carries one and from the
    // city table otherwise.  Text with no US server string is unchanged, and
    // running it over already-expanded text is a no-op.
    QString withUsStates(const QString& text);

    // An SVG resource as a pixmap of `size` device-independent pixels, sharp at
    // the device pixel ratio `dpr`. A valid `tint` replaces its colors.
    QPixmap svgPixmap(const QString& resourcePath, const QSize& size, qreal dpr, const QColor& tint = QColor());

    // Draws an SVG resource into `rect`, sharp on whatever `painter` paints on.
    // What was drawn is cached, so this is cheap to call from a paint event.
    void drawSvg(QPainter* painter, const QRectF& rect, const QString& resourcePath, const QColor& tint = QColor());

    // An SVG resource as an icon that stays sharp when the display's scale changes.
    QIcon svgIcon(const QString& resourcePath, const QSize& size, const QColor& tint = QColor());

    // A square SVG resource as an icon for the desktop to show (the tray, the
    // window, a notification). The desktop asks for sizes in pixels, for which
    // Qt only ever hands out an svgIcon()'s 1x pixmap, so this has plain ones.
    QIcon svgDesktopIcon(const QString& resourcePath, int size);

    // Return a QIcon for the given country code using the embedded /flags/
    // resources (e.g. "US" -> :/flags/us).  Icons are cached so each SVG is
    // only decoded once per session.  Returns a null QIcon if no flag exists.
    QIcon flagIcon(const QString& countryCode);
} // namespace GeoUtils

