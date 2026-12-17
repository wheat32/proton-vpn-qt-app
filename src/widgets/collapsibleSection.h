#pragma once

// collapsibleSection.h
// A titled section that keeps its content hidden until its header, a row with
// a chevron, is clicked. Used for the settings most people never need
// ("Advanced"). The section is one outlined panel: open, its content sits
// inside it under the header, so it reads as part of the section.

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMargins>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <QWidget>
#include "chevronLabel.h"
#include "styleUtils.h"

class CollapsibleSection : public QWidget
{
    Q_OBJECT

public:
    explicit CollapsibleSection(const QString& title, QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("collapsibleSection"));
        setAttribute(Qt::WA_StyledBackground);
        QVBoxLayout* outer = new QVBoxLayout(this);
        // Inside the panel's outline.
        outer->setContentsMargins(BORDER, BORDER, BORDER, BORDER);
        outer->setSpacing(0);

        m_header = new QWidget(this);
        m_header->setObjectName(QStringLiteral("collapsibleHeader"));
        m_header->setAttribute(Qt::WA_StyledBackground);
        m_header->setAttribute(Qt::WA_Hover);
        m_header->setCursor(Qt::PointingHandCursor);
        m_header->setFocusPolicy(Qt::TabFocus);
        m_header->installEventFilter(this);
        m_headerLayout = new QHBoxLayout(m_header);
        QVBoxLayout* text = new QVBoxLayout();
        text->setSpacing(TEXT_SPACING);
        QLabel* titleLabel = new QLabel(title, m_header);
        titleLabel->setObjectName(QStringLiteral("collapsibleTitle"));
        titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        text->addWidget(titleLabel);
        m_summary = new QLabel(m_header);
        m_summary->setObjectName(QStringLiteral("settingsDesc"));
        m_summary->setWordWrap(true);
        m_summary->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_summary->hide();
        text->addWidget(m_summary);
        m_headerLayout->addLayout(text, 1);
        m_chevron = new ChevronLabel(m_header);
        m_headerLayout->addWidget(m_chevron);
        outer->addWidget(m_header);

        m_content = new QWidget(this);
        m_contentLayout = new QVBoxLayout(m_content);
        m_contentLayout->setContentsMargins(0, 0, 0, 0);
        m_contentLayout->setSpacing(0);
        m_content->setVisible(false);
        outer->addWidget(m_content);
    }

    // Where the section's widgets go.
    [[nodiscard]] QWidget* content() const { return m_content; }
    [[nodiscard]] QVBoxLayout* contentLayout() const { return m_contentLayout; }

    void setHeaderMargins(const QMargins& margins) const { m_headerLayout->setContentsMargins(margins); }
    // What the section holds, under its title while it is collapsed.
    void setSummary(const QString& summary)
    {
        m_summary->setText(summary);
        m_summary->setVisible(summary.isEmpty() == false && m_expanded == false);
    }

    [[nodiscard]] bool isExpanded() const { return m_expanded; }

    void setExpanded(const bool expanded)
    {
        if (m_expanded == expanded) return;
        m_expanded = expanded;
        m_content->setVisible(expanded);
        m_summary->setVisible(m_summary->text().isEmpty() == false && expanded == false);
        m_chevron->setExpanded(expanded);
        setStyleProperty(this, "expanded", expanded);
        setStyleProperty(m_header, "expanded", expanded);
        emit expandedChanged(expanded);
    }

signals:
    void expandedChanged(bool expanded);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_header)
        {
            if (event->type() == QEvent::MouseButtonRelease
                && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton)
            {
                setExpanded(m_expanded == false);
                return true;
            }
            if (event->type() == QEvent::KeyPress)
            {
                const int key = static_cast<QKeyEvent*>(event)->key();
                if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter)
                {
                    setExpanded(m_expanded == false);
                    return true;
                }
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    static constexpr int TEXT_SPACING = 2;
    static constexpr int BORDER       = 1;

    QWidget*      m_header        = nullptr;
    QLabel*       m_summary       = nullptr;
    QHBoxLayout*  m_headerLayout  = nullptr;
    ChevronLabel* m_chevron       = nullptr;
    QWidget*      m_content       = nullptr;
    QVBoxLayout*  m_contentLayout = nullptr;
    bool          m_expanded      = false;
};
