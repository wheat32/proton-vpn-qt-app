#pragma once

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QWidget>
#include "chevronLabel.h"

// Shown to free accounts above the settings only Plus members can change:
// a "VPN Plus" pill and why they are out of reach, in a dashed box. Those
// settings are of no use to a free account, so this is also their header:
// they stay folded away until it is clicked.
class PlusDivider : public QWidget
{
    static constexpr int H_MARGIN = 12;
    static constexpr int V_MARGIN = 9;
    static constexpr int SPACING  = 10;

    Q_OBJECT

public:
    explicit PlusDivider(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("plusDivider"));
        setAttribute(Qt::WA_StyledBackground);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);

        QHBoxLayout* hl = new QHBoxLayout(this);
        hl->setContentsMargins(H_MARGIN, V_MARGIN, H_MARGIN, V_MARGIN);
        hl->setSpacing(SPACING);

        // The Account page's plan pill.
        QLabel* badge = new QLabel(tr("VPN Plus"), this);
        badge->setObjectName(QStringLiteral("planBadge"));
        badge->setProperty("plan", QStringLiteral("plus"));
        badge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        badge->setAttribute(Qt::WA_TransparentForMouseEvents);
        hl->addWidget(badge, 0, Qt::AlignVCenter);

        QLabel* label = new QLabel(tr("The CLI allows these settings only on VPN Plus."), this);
        label->setObjectName(QStringLiteral("settingsDesc"));
        label->setWordWrap(true);
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        hl->addWidget(label, 1);

        m_chevron = new ChevronLabel(this);
        hl->addWidget(m_chevron);
    }

    [[nodiscard]] bool isExpanded() const { return m_expanded; }

    void setExpanded(const bool expanded)
    {
        if (m_expanded == expanded) return;
        m_expanded = expanded;
        m_chevron->setExpanded(expanded);
        emit expandedChanged(expanded);
    }

signals:
    void expandedChanged(bool expanded);

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            setExpanded(m_expanded == false);
        }
        QWidget::mouseReleaseEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const int key = event->key();
        if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter)
        {
            setExpanded(m_expanded == false);
            return;
        }
        QWidget::keyPressEvent(event);
    }

private:
    ChevronLabel* m_chevron  = nullptr;
    bool          m_expanded = false;
};
