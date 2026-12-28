#pragma once

// svgLabel.h
// A label showing an SVG, drawn at the scale of the display it is on. A
// QLabel keeps the pixmap it was given, which another scale makes blurry.

#include <QLabel>
#include <QPainter>
#include <QStyle>
#include "../geoUtils.h"

class SvgLabel : public QLabel
{
public:
    explicit SvgLabel(QWidget* parent = nullptr)
        : QLabel(parent)
    {
    }

    SvgLabel(const QString& resourcePath, const QSize& size, const QColor& tint = QColor(), QWidget* parent = nullptr)
        : QLabel(parent)
    {
        setSvg(resourcePath, size, tint);
    }

    // `size` in device-independent pixels; an invalid tint keeps the SVG's own colors.
    void setSvg(const QString& resourcePath, const QSize& size, const QColor& tint = QColor())
    {
        m_resourcePath = resourcePath;
        m_size = size;
        m_tint = tint;
        updateGeometry();
        update();
    }

    [[nodiscard]] QSize sizeHint() const override { return m_size.grownBy(contentsMargins()); }
    [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QLabel::paintEvent(event); // the style sheet's background and border
        if (m_resourcePath.isEmpty() == true) return;
        QPainter painter(this);
        GeoUtils::drawSvg(&painter, QStyle::alignedRect(layoutDirection(), alignment(), m_size, contentsRect()),
                          m_resourcePath, m_tint);
    }

private:
    QString m_resourcePath;
    QSize m_size{0, 0};
    QColor m_tint;
};
