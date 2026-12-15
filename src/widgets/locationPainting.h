#pragma once

#include <QColor>
#include <QPixmap>
#include <QRect>
#include <QString>

class QPainter;

// What the Countries page's list (LocationList) and its country index
// (CountryIndex) draw alike.
namespace LocationPainting
{
// The colors that depend on the theme.
struct Colors
{
    QColor text;
    QColor muted;
    QColor hover;
    QColor selected;
    QColor guide;
    QColor button;
    QColor buttonHover;
    QColor buttonText;
    QColor locked;
    QColor lockedText;
    QColor connected;
};

// The current theme's.
const Colors& colors();

// An SVG drawn once at this size (and tint) and kept: rows are drawn on every scroll.
QPixmap cachedSvg(const QString& resource, int width, int height, const QColor& tint = QColor());

// A country's flag, with rounded corners and a hairline edge.
void drawFlag(QPainter* painter, const QRect& rect, const QString& countryCode);

// A hovered or selected row's rounded highlight.
void drawRowBackground(QPainter* painter, const QRect& row, const QColor& color);
} // namespace LocationPainting
