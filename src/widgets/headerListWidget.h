#pragma once

#include <QListWidget>
#include <QResizeEvent>

// A list with a header row above its rows, as a table has: inside the list's
// frame and exactly as wide as the rows, so columns in the header line up
// with columns in the rows' widgets. The header does not scroll.
class HeaderListWidget : public QListWidget
{
    Q_OBJECT

public:
    explicit HeaderListWidget(QWidget* parent = nullptr)
        : QListWidget(parent)
    {
    }

    // The list takes `header` over; it starts hidden.
    void setHeader(QWidget* header)
    {
        m_header = header;
        m_header->setParent(this);
        m_header->setVisible(false);
        placeHeader();
    }

    void setHeaderVisible(const bool visible)
    {
        if (m_header == nullptr) return;
        m_header->setVisible(visible);
        placeHeader();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QListWidget::resizeEvent(event);
        placeHeader();
    }

    void updateGeometries() override
    {
        QListWidget::updateGeometries();
        placeHeader();
    }

private:
    // Makes room above the rows for the header and puts it there.
    void placeHeader()
    {
        const bool shown = m_header != nullptr && m_header->isVisibleTo(this);
        const int height = shown == true ? m_header->sizeHint().height() : 0;
        if (viewportMargins().top() != height)
        {
            setViewportMargins(0, height, 0, 0);
        }
        if (shown == false) return;
        const QRect rows = viewport()->geometry();
        m_header->setGeometry(rows.x(), rows.y() - height, rows.width(), height);
    }

    QWidget* m_header = nullptr;
};
