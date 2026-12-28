#pragma once

// copyButton.h
// A button with the clipboard icon, in the text color of the current theme.

#include <QEvent>
#include <QGuiApplication>
#include <QPalette>
#include <QPushButton>
#include "../geoUtils.h"

class CopyButton : public QPushButton
{
public:
    explicit CopyButton(const int iconSize, QWidget* parent = nullptr)
        : QPushButton(parent)
    {
        setIconSize({iconSize, iconSize});
        setCursor(Qt::PointingHandCursor);
        refreshIcon();
    }

protected:
    void changeEvent(QEvent* event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::PaletteChange)
        {
            refreshIcon();
        }
    }

private:
    void refreshIcon()
    {
        setIcon(GeoUtils::svgIcon(QStringLiteral(":/assets/clipboard2-plus.svg"), iconSize(),
                                  QGuiApplication::palette().color(QPalette::WindowText)));
    }
};
