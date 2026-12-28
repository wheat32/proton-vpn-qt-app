#pragma once

// scaledIcon.h
// Icons drawn at several device pixel ratios. A QIcon made from one pixmap is
// only sharp at the ratio it was made for, while the display's can change as
// the app runs; with these, Qt has a sharp one to pick at any scale.

#include <QGuiApplication>
#include <QIcon>
#include <QList>
#include <QPainter>
#include <QPixmap>
#include <QSizeF>
#include "pixmapCache.h"

namespace ScaledIconDetail
{
constexpr qreal RATIOS[] = {1.0, 1.5, 2.0, 3.0};
} // namespace ScaledIconDetail

// Adds what `draw(QPainter*)` draws on `size` device-independent pixels.
template <typename Draw>
void addScaledPixmaps(QIcon& icon, const QSizeF& size, Draw&& draw, const QIcon::Mode mode = QIcon::Normal,
                      const QIcon::State state = QIcon::Off)
{
    QList<qreal> ratios(std::begin(ScaledIconDetail::RATIOS), std::end(ScaledIconDetail::RATIOS));
    // The current one exactly, so nothing is resized in the usual case.
    const qreal current = qGuiApp->devicePixelRatio();
    if (ratios.contains(current) == false)
    {
        ratios.append(current);
    }
    for (const qreal ratio : ratios)
    {
        QPixmap pixmap = blankPixmap(size, ratio);
        QPainter painter(&pixmap);
        draw(&painter);
        painter.end();
        icon.addPixmap(pixmap, mode, state);
    }
}

template <typename Draw>
QIcon scaledIcon(const QSizeF& size, Draw&& draw)
{
    QIcon icon;
    addScaledPixmaps(icon, size, draw);
    return icon;
}
