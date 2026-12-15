#include "locationPainting.h"
#include "../geoUtils.h"
#include "../themeManager.h"

#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>

namespace
{
// A row's highlight, inset from the list's edges.
constexpr int   ROW_MARGIN_X = 4;
constexpr int   ROW_MARGIN_Y = 1;
constexpr qreal ROW_RADIUS   = 6.0;

constexpr qreal  FLAG_RADIUS = 3.0;
constexpr QColor FLAG_EDGE(0x80, 0x80, 0x80, 0x5a);
// Half a pixel, which puts a one pixel wide line on whole pixels.
constexpr qreal  HALF_PIXEL  = 0.5;
} // namespace

namespace LocationPainting
{
const Colors& colors()
{
    static const Colors dark = {
        .text = QColor(0xea, 0xea, 0xea),
        .muted = QColor(0x99, 0x99, 0xbb),
        .hover = QColor(0x2d, 0x2d, 0x4a),
        .selected = QColor(0x3a, 0x2d, 0x7a),
        .guide = QColor(0x3a, 0x3a, 0x55),
        .button = QColor(0x6d, 0x4a, 0xff),
        .buttonHover = QColor(0x5a, 0x3d, 0xe0),
        .buttonText = QColor(0xff, 0xff, 0xff),
        .locked = QColor(0x2a, 0x2a, 0x45),
        .lockedText = QColor(0x88, 0x88, 0xaa),
        .connected = QColor(0x4c, 0xd3, 0x8a),
    };
    static const Colors light = {
        .text = QColor(0x1a, 0x1a, 0x2e),
        .muted = QColor(0x5a, 0x5a, 0x7a),
        .hover = QColor(0xec, 0xec, 0xf8),
        .selected = QColor(0xd8, 0xcc, 0xff),
        .guide = QColor(0xd4, 0xd4, 0xe4),
        .button = QColor(0x6d, 0x4a, 0xff),
        .buttonHover = QColor(0x5a, 0x3d, 0xe0),
        .buttonText = QColor(0xff, 0xff, 0xff),
        .locked = QColor(0xe4, 0xe4, 0xee),
        .lockedText = QColor(0x6a, 0x6a, 0x85),
        .connected = QColor(0x15, 0x7a, 0x47),
    };
    return ThemeManager::isDark() == true ? dark : light;
}

QPixmap cachedSvg(const QString& resource, const int width, const int height, const QColor& tint)
{
    static QHash<QString, QPixmap> cache;
    const QString key = QStringLiteral("%1 %2x%3 %4 @%5")
                            .arg(resource).arg(width).arg(height).arg(tint.isValid() == true ? tint.name() : QString())
                            .arg(qGuiApp->devicePixelRatio());
    const auto cached = cache.constFind(key);
    if (cached != cache.constEnd())
    {
        return cached.value();
    }
    const QPixmap pixmap = tint.isValid() == true ? GeoUtils::svgPixmap(resource, width, height, tint)
                                                  : GeoUtils::svgPixmap(resource, width, height);
    cache.insert(key, pixmap);
    return pixmap;
}

void drawFlag(QPainter* painter, const QRect& rect, const QString& countryCode)
{
    const QRectF flagRect = QRectF(rect).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL);
    QPainterPath rounded;
    rounded.addRoundedRect(flagRect, FLAG_RADIUS, FLAG_RADIUS);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setClipPath(rounded);
    painter->drawPixmap(rect, cachedSvg(QStringLiteral(":/flags/") + countryCode.toLower(), rect.width(),
                                        rect.height()));
    painter->setClipping(false);
    painter->setPen(FLAG_EDGE);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(flagRect, FLAG_RADIUS, FLAG_RADIUS);
    painter->restore();
}

void drawRowBackground(QPainter* painter, const QRect& row, const QColor& color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(QRectF(row).adjusted(ROW_MARGIN_X, ROW_MARGIN_Y, -ROW_MARGIN_X, -ROW_MARGIN_Y),
                             ROW_RADIUS, ROW_RADIUS);
    painter->restore();
}
} // namespace LocationPainting
