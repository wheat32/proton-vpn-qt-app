#include "countryIndex.h"
#include "locationPainting.h"

#include <QEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <algorithm>

namespace
{
constexpr int CODE_ROLE = Qt::UserRole;

// A row, its flag (as the list's, smaller), and the name after it.
constexpr int ROW_H         = 34;
constexpr int CONTENT_LEFT  = 12;
constexpr int CONTENT_RIGHT = 10;
constexpr int FLAG_W        = 24;
constexpr int FLAG_H        = 18;
constexpr int FLAG_GAP      = 10;
constexpr int TEXT_LEFT     = CONTENT_LEFT + FLAG_W + FLAG_GAP;
// Rounding in the names' measured widths.
constexpr int FIT_SLACK     = 2;
} // namespace

class CountryIndexDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option)
        Q_UNUSED(index)
        return QSize(0, ROW_H);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const LocationPainting::Colors& c = LocationPainting::colors();
        const QRect row = option.rect;
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        painter->save();
        if (selected == true || hovered == true)
        {
            LocationPainting::drawRowBackground(painter, row, selected == true ? c.selected : c.hover);
        }
        LocationPainting::drawFlag(painter,
                                   QRect(row.left() + CONTENT_LEFT, row.top() + (row.height() - FLAG_H) / 2, FLAG_W,
                                         FLAG_H),
                                   index.data(CODE_ROLE).toString());
        QFont font = option.font;
        if (selected == true)
        {
            font.setWeight(QFont::DemiBold);
        }
        painter->setFont(font);
        painter->setPen(c.text);
        const QRect text = textRect(row);
        painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                                        text.width()));
        painter->restore();
    }

    // The full name, where it is cut short.
    bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
    {
        const QString name = index.data(Qt::DisplayRole).toString();
        const bool cut = QFontMetrics(option.font).horizontalAdvance(name) > textRect(option.rect).width();
        if (event->type() != QEvent::ToolTip || cut == false)
        {
            QToolTip::hideText();
            return true;
        }
        QToolTip::showText(event->globalPos(), name, view->viewport());
        return true;
    }

private:
    static QRect textRect(const QRect& row)
    {
        return row.adjusted(TEXT_LEFT, 0, -CONTENT_RIGHT, 0);
    }
};

CountryIndex::CountryIndex(QWidget* parent) : QListView(parent), m_model(new QStandardItemModel(this))
{
    setObjectName(QStringLiteral("countryIndex"));
    setModel(m_model);
    setItemDelegate(new CountryIndexDelegate(this));
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setUniformItemSizes(true);
    setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setAccessibleName(tr("Jump to a country"));

    connect(this, &QListView::clicked, this, [this](const QModelIndex& index)
    {
        emit countryPicked(index.data(CODE_ROLE).toString());
    });
    connect(selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current)
    {
        if (m_byKeyboard == false || current.isValid() == false) return;
        emit countryPicked(current.data(CODE_ROLE).toString());
    });
}

void CountryIndex::setCountries(const QList<Country>& countries)
{
    if (countries == m_countries) return;
    m_countries = countries;
    m_model->clear();
    for (const auto& [code, name] : countries)
    {
        QStandardItem* item = new QStandardItem(name);
        item->setData(code, CODE_ROLE);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        m_model->appendRow(item);
    }
}

int CountryIndex::fittingWidth(const QStringList& names) const
{
    // The current country's name is drawn bold, so measured bold.
    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(bold);
    int widest = 0;
    for (const QString& name : names)
    {
        widest = std::max(widest, metrics.horizontalAdvance(name));
    }
    return TEXT_LEFT + widest + CONTENT_RIGHT + FIT_SLACK + verticalScrollBar()->sizeHint().width()
         + 2 * frameWidth();
}

void CountryIndex::follow(const QString& countryCode)
{
    for (int row = 0; row < m_countries.size(); ++row)
    {
        if (m_countries.at(row).first.compare(countryCode, Qt::CaseInsensitive) != 0) continue;
        const QModelIndex index = m_model->index(row, 0);
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
        // Brought to the middle once it would leave the view, rather than dragged along an edge.
        if (viewport()->rect().contains(visualRect(index)) == false)
        {
            scrollTo(index, QAbstractItemView::PositionAtCenter);
        }
        return;
    }
    selectionModel()->clear();
}

void CountryIndex::keyPressEvent(QKeyEvent* event)
{
    // Enter jumps back to the current country, wherever the list has been scrolled.
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentIndex().isValid() == true)
    {
        emit countryPicked(currentIndex().data(CODE_ROLE).toString());
        event->accept();
        return;
    }
    // Arrows, Page Up and Down, and typing a name's first letters.
    m_byKeyboard = true;
    QListView::keyPressEvent(event);
    m_byKeyboard = false;
}

void CountryIndex::mouseMoveEvent(QMouseEvent* event)
{
    QListView::mouseMoveEvent(event);
    const bool onCountry = indexAt(event->position().toPoint()).isValid();
    viewport()->setCursor(onCountry == true ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void CountryIndex::changeEvent(QEvent* event)
{
    QListView::changeEvent(event);
    // The rows' colors follow the theme.
    if (event->type() == QEvent::PaletteChange)
    {
        viewport()->update();
    }
}
