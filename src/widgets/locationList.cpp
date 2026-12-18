#include "locationList.h"
#include "locationPainting.h"
#include "../favoritesManager.h"
#include "../uiHelpers.h"
#include "../cli/serverFilters.h"
#include "../rating/ratingFormat.h"

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <algorithm>
#include <array>
#include <optional>

namespace
{
// Which row of the model an item is: its country, and its city in that
// country, or the country's own row, or the line shown in place of its cities.
constexpr int COUNTRY_ROLE = Qt::UserRole;
constexpr int CITY_ROLE    = Qt::UserRole + 1;
constexpr int COUNTRY_ROW  = -1;
constexpr int MESSAGE_ROW  = -2;

// Row heights, and the titles' row.
constexpr int COUNTRY_ROW_H = 52;
constexpr int CITY_ROW_H    = 40;
constexpr int MESSAGE_ROW_H = 36;
constexpr int HEADER_H      = 30;

// The flag, and the text after it; a city's text lines up with its country's.
constexpr int    CONTENT_LEFT = 12;
constexpr int    FLAG_W       = 28;
constexpr int    FLAG_H       = 21;
constexpr int    FLAG_GAP     = 12;
constexpr int    TEXT_LEFT    = CONTENT_LEFT + FLAG_W + FLAG_GAP;
// Half a pixel, which puts a one pixel wide line on whole pixels.
constexpr qreal  HALF_PIXEL   = 0.5;
// A country's second line, and the room between its two lines.
constexpr int    SUBTITLE_PX  = 11;
constexpr int    LINE_GAP     = 2;
// The line down from a country's flag past its cities, and the dot on it at
// the city the VPN is connected to.
constexpr int    GUIDE_X      = CONTENT_LEFT + FLAG_W / 2;
constexpr int    DOT_D        = 8;
constexpr int    DOT_HIT      = 16;

// A city's feature icons, after its name.
constexpr int FEATURE_ICON      = 14;
constexpr int FEATURE_GAP       = 4;
constexpr int TITLE_FEATURE_GAP = 8;

// The room a city's feature icons take after its name.
constexpr int featuresWidth(const int count)
{
    return count == 0 ? 0 : TITLE_FEATURE_GAP + count * FEATURE_ICON + (count - 1) * FEATURE_GAP;
}

// The parts along a row's right edge, from the right: the chevron, the
// button, the star, the download speed and the latency. The title keeps at
// least its least width: the button stops having a place of its own first,
// drawn over the star and the columns while it shows, then the columns go.
// A city's feature icons always show; its name is cut short for them before a
// column goes, down to the least width.
constexpr int   CONTENT_RIGHT = 8;
constexpr int   PART_GAP      = 6;
constexpr int   CHEVRON_W     = 20;
constexpr int   CHEVRON_ARM   = 4;
constexpr qreal CHEVRON_PEN   = 1.6;
constexpr int   STAR_W        = 24;
constexpr int   STAR_ICON     = 16;
constexpr int   LATENCY_W     = 64;
constexpr int   DOWNLOAD_W    = 84;
constexpr int   MIN_TITLE_W   = 120;
constexpr int   BUTTON_H      = 28;
constexpr int   BUTTON_PAD_X  = 14;
constexpr int   BUTTON_MIN_W  = 76;
constexpr qreal BUTTON_RADIUS = 6.0;
constexpr int   BUTTON_PX     = 12;
constexpr int   LOCK_ICON     = 12;
constexpr int   LOCK_GAP      = 6;

// The columns' titles.
constexpr int   HEADER_PX     = 11;
const QString   SORT_UP       = QStringLiteral(" ▲");
const QString   SORT_DOWN     = QStringLiteral(" ▼");

constexpr QColor STAR_FILLED(0xff, 0xd2, 0x4a);
constexpr QColor STAR_EMPTY(0x77, 0x77, 0x99);

using LocationPainting::Colors;
using LocationPainting::cachedSvg;
using LocationPainting::colors;

QFont sizedFont(const QFont& base, const int pixels, const QFont::Weight weight)
{
    QFont font = base;
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

QFont countryFont(const QFont& base)
{
    QFont font = base;
    font.setWeight(QFont::DemiBold);
    return font;
}

QString connectedText()
{
    return QCoreApplication::translate("LocationList", "Connected");
}

// The features a city's row shows icons for, in kServerFeatures' order.
QList<int> featureIndices(const QString& features)
{
    QList<int> indices;
    for (int i = 0; i < kServerFeatureCount; ++i)
    {
        if (ServerFilters::hasFeature(features, kServerFeatures[i].keyword) == true)
        {
            indices.append(i);
        }
    }
    return indices;
}

// A part's place across a row: its left edge and width.
struct Span
{
    int left = 0;
    int width = 0;

    [[nodiscard]] bool shown() const { return width > 0; }
    [[nodiscard]] QRect in(const QRect& row) const
    {
        return shown() == true ? QRect(left, row.top(), width, row.height()) : QRect();
    }
};
} // namespace

// ============================================================
// LocationDelegate
// ============================================================
class LocationDelegate : public QStyledItemDelegate
{
public:
    explicit LocationDelegate(LocationList* list) : QStyledItemDelegate(list), m_list(list) {}

    // The parts along the right edge, the same for every row of a width so
    // that they line up (and the titles above them too).
    struct Columns
    {
        Span chevron;
        Span button;
        Span star;
        Span download;
        Span latency;
        int textLeft = 0;
        int textRight = 0;
        // The button covers the star and the columns while it shows.
        bool buttonOver = false;
    };

    // Where a row's parts are.
    struct Geometry
    {
        Columns columns;
        QRect flag;
        QRect text;
        QString title;      // cut short to its room
        QRect connected;    // a country's "Connected", or a city's dot
        QList<QPair<int, QRect>> features;  // kServerFeatures index, icon
    };

    [[nodiscard]] Columns columns(const int left, const int right, const QFont& font) const
    {
        const bool latency = m_list->latencyColumn();
        const bool download = m_list->downloadColumn();
        // The most columns that fit: both, then latency alone, then none.
        const std::array<std::pair<bool, bool>, 3> columnSets = {
            std::pair{latency, download}, std::pair{latency, false}, std::pair{false, false}};
        // With each, names whole with every feature icon (the button in a
        // place of its own, then over the columns), before names cut short.
        const int roomy = MIN_TITLE_W + featuresWidth(kServerFeatureCount);
        const std::array<std::pair<bool, int>, 3> fits = {
            std::pair{false, roomy}, std::pair{true, roomy}, std::pair{true, MIN_TITLE_W}};
        Columns c;
        for (const auto& [withLatency, withDownload] : columnSets)
        {
            for (const auto& [over, least] : fits)
            {
                c = layout(left, right, font, over, withLatency, withDownload);
                if (c.textRight - c.textLeft >= least)
                {
                    return c;
                }
            }
        }
        return c;
    }

    [[nodiscard]] Columns layout(const int left, const int right, const QFont& font, const bool over,
                                 const bool withLatency, const bool withDownload) const
    {
        Columns c;
        c.textLeft = left + TEXT_LEFT;
        int x = right - CONTENT_RIGHT;
        c.chevron = {x - CHEVRON_W, CHEVRON_W};
        x -= CHEVRON_W + PART_GAP;
        const int buttonW = buttonWidth(font);
        c.button = {x - buttonW, buttonW};
        c.buttonOver = over;
        if (over == false)
        {
            x -= buttonW + PART_GAP;
        }
        if (m_list->favoritesShown() == true)
        {
            c.star = {x - STAR_W, STAR_W};
            x -= STAR_W + PART_GAP;
        }
        if (withDownload == true)
        {
            c.download = {x - DOWNLOAD_W, DOWNLOAD_W};
            x -= DOWNLOAD_W;
        }
        if (withLatency == true)
        {
            c.latency = {x - LATENCY_W, LATENCY_W};
            x -= LATENCY_W;
        }
        c.textRight = x - PART_GAP;
        return c;
    }

    [[nodiscard]] Geometry geometry(const QRect& row, const LocationList::Item& item, const QFont& font) const
    {
        Geometry g;
        g.columns = columns(row.left(), row.right(), font);
        const bool country = item.city.isEmpty() == true;
        g.flag = QRect(row.left() + CONTENT_LEFT, row.top() + (row.height() - FLAG_H) / 2, FLAG_W, FLAG_H);
        g.text = QRect(g.columns.textLeft, row.top(), std::max(0, g.columns.textRight - g.columns.textLeft),
                       row.height());

        const QFontMetrics titleMetrics(country == true ? countryFont(font) : font);
        if (country == true)
        {
            g.title = titleMetrics.elidedText(item.title, Qt::ElideRight, g.text.width());
            if (item.connectedTip.isEmpty() == false)
            {
                const QFontMetrics subtitleMetrics(sizedFont(font, SUBTITLE_PX, QFont::DemiBold));
                const QRect subtitle = subtitleRect(g.text, font);
                g.connected = QRect(subtitle.left(), subtitle.top(), subtitleMetrics.horizontalAdvance(connectedText()),
                                    subtitle.height());
            }
            return g;
        }

        if (item.connectedTip.isEmpty() == false)
        {
            g.connected = QRect(row.left() + GUIDE_X - DOT_HIT / 2, row.center().y() - DOT_HIT / 2, DOT_HIT, DOT_HIT);
        }
        // Every feature icon shows; the name is cut short to leave them room.
        const QList<int> features = featureIndices(item.features);
        const int nameWidth = std::max(0, g.text.width() - featuresWidth(static_cast<int>(features.size())));
        g.title = titleMetrics.elidedText(item.title, Qt::ElideRight, nameWidth);
        int x = g.text.left() + titleMetrics.horizontalAdvance(g.title) + TITLE_FEATURE_GAP;
        for (const int feature : features)
        {
            g.features.append({feature, QRect(x, g.text.center().y() - FEATURE_ICON / 2, FEATURE_ICON, FEATURE_ICON)});
            x += FEATURE_ICON + FEATURE_GAP;
        }
        return g;
    }

    [[nodiscard]] LocationList::Part partAt(const QRect& row, const LocationList::Item& item, const QFont& font,
                                            const QPoint& pos, const bool buttonShown, int* feature = nullptr) const
    {
        const Geometry g = geometry(row, item, font);
        const bool country = item.city.isEmpty() == true;
        if (buttonShown == true && buttonRect(g, row).contains(pos) == true) return LocationList::Part::Action;
        if (country == true && g.columns.chevron.in(row).contains(pos) == true) return LocationList::Part::Chevron;
        const bool covered = buttonShown == true && g.columns.buttonOver == true;
        if (covered == false)
        {
            if (g.columns.star.in(row).contains(pos) == true) return LocationList::Part::Star;
            if (g.columns.latency.in(row).contains(pos) == true) return LocationList::Part::Latency;
            if (g.columns.download.in(row).contains(pos) == true) return LocationList::Part::Download;
        }
        if (g.connected.contains(pos) == true) return LocationList::Part::Connected;
        for (const auto& [index, rect] : g.features)
        {
            if (rect.contains(pos) == true)
            {
                if (feature != nullptr)
                {
                    *feature = index;
                }
                return LocationList::Part::Feature;
            }
        }
        return LocationList::Part::Body;
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option)
        if (m_list->messageAt(index).isEmpty() == false)
        {
            return QSize(0, MESSAGE_ROW_H);
        }
        const LocationList::Item* item = m_list->itemAt(index);
        const bool country = item != nullptr && item->city.isEmpty() == true;
        return QSize(0, country == true ? COUNTRY_ROW_H : CITY_ROW_H);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const Colors& c = colors();
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect row = option.rect;
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        const QString message = m_list->messageAt(index);
        const LocationList::Item* item = m_list->itemAt(index);

        if (item != nullptr && (selected == true || hovered == true))
        {
            LocationPainting::drawRowBackground(painter, row, selected == true ? c.selected : c.hover);
        }
        if (index.parent().isValid() == true)
        {
            drawGuide(painter, row, index, c);
        }
        if (message.isEmpty() == false)
        {
            QFont font = option.font;
            font.setItalic(true);
            painter->setFont(font);
            painter->setPen(c.muted);
            const QRect text = row.adjusted(TEXT_LEFT, 0, -CONTENT_RIGHT, 0);
            painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                              QFontMetrics(font).elidedText(message, Qt::ElideRight, text.width()));
            painter->restore();
            return;
        }
        if (item == nullptr)
        {
            painter->restore();
            return;
        }

        const bool country = item->city.isEmpty() == true;
        const Geometry g = geometry(row, *item, option.font);
        const bool buttonShown = selected == true || hovered == true;
        if (country == true)
        {
            drawCountryText(painter, g, *item, option.font, c);
        }
        else
        {
            painter->setFont(option.font);
            painter->setPen(c.text);
            painter->drawText(g.text, Qt::AlignLeft | Qt::AlignVCenter, g.title);
            for (const auto& [feature, rect] : g.features)
            {
                painter->drawPixmap(rect, cachedSvg(QLatin1String(kServerFeatures[feature].resource), FEATURE_ICON,
                                                    FEATURE_ICON));
            }
            if (g.connected.isValid() == true)
            {
                painter->setPen(Qt::NoPen);
                painter->setBrush(c.connected);
                painter->drawEllipse(QPointF(row.left() + GUIDE_X + HALF_PIXEL, QRectF(row).center().y()),
                                     DOT_D / 2.0, DOT_D / 2.0);
            }
        }

        const bool covered = buttonShown == true && g.columns.buttonOver == true;
        if (covered == false)
        {
            drawValue(painter, g.columns.latency.in(row), item->latency, option.font, c);
            drawValue(painter, g.columns.download.in(row), item->download, option.font, c);
            drawStar(painter, g.columns.star.in(row), *item, buttonShown);
        }
        if (buttonShown == true)
        {
            const QRect button = buttonRect(g, row);
            drawButton(painter, button, option.font, hovered == true && button.contains(m_list->hoverPos()) == true, c);
        }
        if (country == true && (option.state & QStyle::State_Children) != 0)
        {
            drawChevron(painter, g.columns.chevron.in(row), (option.state & QStyle::State_Open) != 0, c);
        }
        painter->restore();
    }

    bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
    {
        Q_UNUSED(view)
        const LocationList::Item* item = m_list->itemAt(index);
        if (item == nullptr || event->type() != QEvent::ToolTip)
        {
            QToolTip::hideText();
            return item != nullptr;
        }
        // The pointer is over the row, so its button shows.
        int feature = 0;
        const LocationList::Part part = partAt(option.rect, *item, option.font, event->pos(), true, &feature);
        QString tip;
        switch (part)
        {
            case LocationList::Part::Action:
                tip = m_list->actionLocked() == true ? m_list->lockedTip() : item->actionTip;
                break;

            case LocationList::Part::Star:
                if (m_list->favoritesShown() == true)
                {
                    tip = FavoritesManager::instance().isFavorite(item->countryCode, item->city) == true
                        ? QCoreApplication::translate("LocationList", "Remove from Favorites")
                        : QCoreApplication::translate("LocationList", "Add to Favorites");
                }
                break;

            case LocationList::Part::Latency:
                tip = item->latencyTip;
                break;

            case LocationList::Part::Download:
                tip = item->downloadTip;
                break;

            case LocationList::Part::Connected:
                tip = item->connectedTip;
                break;

            case LocationList::Part::Feature:
                tip = translatedFeatureTooltip(kServerFeatures[feature]);
                break;

            default:
                // The full name, where it is cut short.
                if (geometry(option.rect, *item, option.font).title != item->title)
                {
                    tip = item->title;
                }
                break;
        }
        if (tip.isEmpty() == true)
        {
            QToolTip::hideText();
            return true;
        }
        QToolTip::showText(event->globalPos(), tip, m_list->viewport());
        return true;
    }

private:
    LocationList* m_list;

    [[nodiscard]] int buttonWidth(const QFont& font) const
    {
        const QFontMetrics metrics(sizedFont(font, BUTTON_PX, QFont::DemiBold));
        int width = metrics.horizontalAdvance(m_list->actionText()) + 2 * BUTTON_PAD_X;
        if (m_list->actionLocked() == true)
        {
            width += LOCK_ICON + LOCK_GAP;
        }
        return std::max(BUTTON_MIN_W, width);
    }

    static QRect buttonRect(const Geometry& g, const QRect& row)
    {
        return QRect(g.columns.button.left, row.top() + (row.height() - BUTTON_H) / 2, g.columns.button.width,
                     BUTTON_H);
    }

    // A country's two lines, centered together.
    static QRect titleRect(const QRect& text, const QFont& font)
    {
        const int titleH = QFontMetrics(countryFont(font)).height();
        const int block = titleH + LINE_GAP + QFontMetrics(sizedFont(font, SUBTITLE_PX, QFont::Normal)).height();
        return QRect(text.left(), text.top() + (text.height() - block) / 2, text.width(), titleH);
    }

    static QRect subtitleRect(const QRect& text, const QFont& font)
    {
        const QRect title = titleRect(text, font);
        return QRect(text.left(), title.bottom() + 1 + LINE_GAP, text.width(),
                     QFontMetrics(sizedFont(font, SUBTITLE_PX, QFont::Normal)).height());
    }

    static void drawCountryText(QPainter* painter, const Geometry& g, const LocationList::Item& item,
                                const QFont& font, const Colors& c)
    {
        LocationPainting::drawFlag(painter, g.flag, item.countryCode);
        painter->setFont(countryFont(font));
        painter->setPen(c.text);
        painter->drawText(titleRect(g.text, font), Qt::AlignLeft | Qt::AlignVCenter, g.title);

        // "Connected" in green first, when it is, then the rest.
        QRect subtitle = subtitleRect(g.text, font);
        QString rest = item.subtitle;
        if (g.connected.isValid() == true)
        {
            painter->setFont(sizedFont(font, SUBTITLE_PX, QFont::DemiBold));
            painter->setPen(c.connected);
            painter->drawText(subtitle, Qt::AlignLeft | Qt::AlignVCenter, connectedText());
            subtitle.setLeft(g.connected.right() + 1);
            if (rest.isEmpty() == false)
            {
                rest = QStringLiteral(" · ") + rest;
            }
        }
        const QFont subtitleFont = sizedFont(font, SUBTITLE_PX, QFont::Normal);
        painter->setFont(subtitleFont);
        painter->setPen(c.muted);
        painter->drawText(subtitle, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(subtitleFont).elidedText(rest, Qt::ElideRight, subtitle.width()));
    }

    static void drawGuide(QPainter* painter, const QRect& row, const QModelIndex& index, const Colors& c)
    {
        const bool last = index.row() == index.model()->rowCount(index.parent()) - 1;
        painter->setPen(QPen(c.guide, 1));
        const qreal x = row.left() + GUIDE_X + HALF_PIXEL;
        painter->drawLine(QPointF(x, row.top()), QPointF(x, last == true ? row.center().y() : row.bottom() + 1));
    }

    static void drawValue(QPainter* painter, const QRect& rect, const QString& value, const QFont& font,
                          const Colors& c)
    {
        if (rect.isValid() == false) return;
        painter->setFont(font);
        painter->setPen(value.isEmpty() == true ? c.muted : c.text);
        painter->drawText(rect, Qt::AlignRight | Qt::AlignVCenter,
                          value.isEmpty() == true ? RatingFormat::none() : value);
    }

    void drawStar(QPainter* painter, const QRect& rect, const LocationList::Item& item, const bool rowActive) const
    {
        if (rect.isValid() == false || m_list->favoritesShown() == false) return;
        const bool favorite = FavoritesManager::instance().isFavorite(item.countryCode, item.city);
        // An empty star only on the row being looked at, so the list is not a column of them.
        if (favorite == false && rowActive == false) return;
        const QPixmap star = favorite == true
            ? cachedSvg(QStringLiteral(":/assets/star-fill.svg"), STAR_ICON, STAR_ICON, STAR_FILLED)
            : cachedSvg(QStringLiteral(":/assets/star.svg"), STAR_ICON, STAR_ICON, STAR_EMPTY);
        painter->drawPixmap(QRect(rect.center().x() - STAR_ICON / 2, rect.center().y() - STAR_ICON / 2, STAR_ICON,
                                  STAR_ICON),
                            star);
    }

    void drawButton(QPainter* painter, const QRect& rect, const QFont& font, const bool pointed,
                    const Colors& c) const
    {
        const bool locked = m_list->actionLocked();
        painter->setPen(Qt::NoPen);
        painter->setBrush(locked == true ? c.locked : pointed == true ? c.buttonHover : c.button);
        painter->drawRoundedRect(QRectF(rect), BUTTON_RADIUS, BUTTON_RADIUS);
        const QFont textFont = sizedFont(font, BUTTON_PX, QFont::DemiBold);
        painter->setFont(textFont);
        painter->setPen(locked == true ? c.lockedText : c.buttonText);
        if (locked == false)
        {
            painter->drawText(rect, Qt::AlignCenter, m_list->actionText());
            return;
        }
        // The lock, then the text, centered together.
        const int textW = QFontMetrics(textFont).horizontalAdvance(m_list->actionText());
        const int left = rect.center().x() - (LOCK_ICON + LOCK_GAP + textW) / 2;
        painter->drawPixmap(QRect(left, rect.center().y() - LOCK_ICON / 2, LOCK_ICON, LOCK_ICON),
                            cachedSvg(QStringLiteral(":/assets/lock-fill.svg"), LOCK_ICON, LOCK_ICON, c.lockedText));
        painter->drawText(QRect(left + LOCK_ICON + LOCK_GAP, rect.top(), rect.right() - left, rect.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, m_list->actionText());
    }

    // Pointing right when closed, down when open.
    static void drawChevron(QPainter* painter, const QRect& rect, const bool open, const Colors& c)
    {
        const QPointF center = QRectF(rect).center();
        const qreal half = CHEVRON_ARM / 2.0;
        QPainterPath path;
        if (open == true)
        {
            path.moveTo(center.x() - CHEVRON_ARM, center.y() - half);
            path.lineTo(center.x(), center.y() + half);
            path.lineTo(center.x() + CHEVRON_ARM, center.y() - half);
        }
        else
        {
            path.moveTo(center.x() - half, center.y() - CHEVRON_ARM);
            path.lineTo(center.x() + half, center.y());
            path.lineTo(center.x() - half, center.y() + CHEVRON_ARM);
        }
        painter->setPen(QPen(c.muted, CHEVRON_PEN, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
    }
};

// ============================================================
// LocationHeader: the columns' titles, which sort by them
// ============================================================
class LocationHeader : public QHeaderView
{
public:
    explicit LocationHeader(LocationList* list) : QHeaderView(Qt::Horizontal, list), m_list(list)
    {
        setObjectName(QStringLiteral("locationListHeader"));
        setSectionsClickable(false);
        setSectionsMovable(false);
        setStretchLastSection(true);
        setMouseTracking(true);
    }

    [[nodiscard]] QSize sizeHint() const override
    {
        return QSize(QHeaderView::sizeHint().width(), HEADER_H);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        const Colors& c = colors();
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        // The list's own background, whichever card it is in.
        painter.fillRect(viewport()->rect(), m_list->viewport()->palette().brush(m_list->viewport()->backgroundRole()));
        painter.setFont(sizedFont(m_list->font(), HEADER_PX, QFont::DemiBold));
        for (const auto& [key, rect, alignment] : titles())
        {
            const bool pointed = rect.contains(m_pointer) == true;
            const bool sorted = key == m_list->sortKey();
            painter.setPen(pointed == true || sorted == true ? c.text : c.muted);
            painter.drawText(rect, alignment | Qt::AlignVCenter, title(key));
        }
        painter.setPen(QPen(c.guide, 1));
        const qreal y = viewport()->height() - HALF_PIXEL;
        painter.drawLine(QPointF(0, y), QPointF(viewport()->width(), y));
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        m_pointer = event->position().toPoint();
        viewport()->setCursor(keyAt(m_pointer).has_value() == true ? Qt::PointingHandCursor : Qt::ArrowCursor);
        viewport()->update();
    }

    void leaveEvent(QEvent* event) override
    {
        QHeaderView::leaveEvent(event);
        m_pointer = QPoint(-1, -1);
        viewport()->update();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        event->accept();
        if (event->button() != Qt::LeftButton) return;
        const std::optional<LocationSort::Key> key = keyAt(event->position().toPoint());
        if (key.has_value() == true)
        {
            emit m_list->sortRequested(*key);
        }
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        event->accept();
    }

private:
    LocationList* m_list;
    QPoint m_pointer = QPoint(-1, -1);

    struct Title
    {
        LocationSort::Key key;
        QRect rect;
        Qt::Alignment alignment;
    };

    [[nodiscard]] QList<Title> titles() const
    {
        const QRect full = viewport()->rect();
        const LocationDelegate::Columns columns = m_list->delegate()->columns(full.left(), full.right(), m_list->font());
        QList<Title> list;
        list.append({LocationSort::Key::Name,
                     QRect(columns.textLeft, full.top(), std::max(0, columns.textRight - columns.textLeft),
                           full.height()),
                     Qt::AlignLeft});
        if (columns.latency.shown() == true)
        {
            list.append({LocationSort::Key::Latency, columns.latency.in(full), Qt::AlignRight});
        }
        if (columns.download.shown() == true)
        {
            list.append({LocationSort::Key::Download, columns.download.in(full), Qt::AlignRight});
        }
        return list;
    }

    [[nodiscard]] QString title(const LocationSort::Key key) const
    {
        QString text;
        switch (key)
        {
            case LocationSort::Key::Latency:
                text = QCoreApplication::translate("LocationList", "Latency");
                break;

            case LocationSort::Key::Download:
                text = QCoreApplication::translate("LocationList", "Download");
                break;

            default:
                text = QCoreApplication::translate("LocationList", "Name");
                break;
        }
        if (key != m_list->sortKey())
        {
            return text;
        }
        return text + (m_list->sortOrder() == Qt::AscendingOrder ? SORT_UP : SORT_DOWN);
    }

    // The title under the pointer, by the width of its text.
    [[nodiscard]] std::optional<LocationSort::Key> keyAt(const QPoint& pos) const
    {
        const QFontMetrics metrics(sizedFont(m_list->font(), HEADER_PX, QFont::DemiBold));
        for (const auto& [key, rect, alignment] : titles())
        {
            const int width = std::min(rect.width(), metrics.horizontalAdvance(title(key)));
            const QRect text = alignment == Qt::AlignLeft ? QRect(rect.left(), rect.top(), width, rect.height())
                                                          : QRect(rect.right() - width, rect.top(), width, rect.height());
            if (text.contains(pos) == true)
            {
                return key;
            }
        }
        return std::nullopt;
    }
};

// ============================================================
// LocationList
// ============================================================
LocationList::LocationList(QWidget* parent)
    : QTreeView(parent), m_model(new QStandardItemModel(this)), m_delegate(new LocationDelegate(this)),
      m_header(new LocationHeader(this)), m_actionText(tr("Connect"))
{
    setObjectName(QStringLiteral("locationList"));
    setModel(m_model);
    setHeader(m_header);
    setItemDelegate(m_delegate);
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setUniformRowHeights(false);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setExpandsOnDoubleClick(false);
    setAllColumnsShowFocus(true);
    setMouseTracking(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAnimated(true);
    setFocusPolicy(Qt::StrongFocus);

    // Only what the user does: a rebuild opens and selects rows too.
    connect(this, &QTreeView::expanded, this, [this](const QModelIndex& index)
    {
        if (m_rebuilding == true) return;
        const Item* item = itemAt(index);
        if (item == nullptr) return;
        m_open.insert(item->countryCode);
        m_closed.remove(item->countryCode);
        emit countryOpened(item->countryCode);
    });
    connect(this, &QTreeView::collapsed, this, [this](const QModelIndex& index)
    {
        if (m_rebuilding == true) return;
        const Item* item = itemAt(index);
        if (item == nullptr) return;
        m_open.remove(item->countryCode);
        m_closed.insert(item->countryCode);
    });
    connect(selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current)
    {
        if (m_rebuilding == true) return;
        const Item* item = itemAt(current);
        m_selectedCode = item != nullptr ? item->countryCode : QString();
        m_selectedCity = item != nullptr ? item->city : QString();
    });
    // A star changed here, in a menu or on the home page.
    connect(&FavoritesManager::instance(), &FavoritesManager::changed, viewport(),
            qOverload<>(&QWidget::update));
}

void LocationList::setItems(const QList<Item>& countries)
{
    m_rebuilding = true;
    const int scroll = verticalScrollBar()->value();
    const bool animated = isAnimated();
    setAnimated(false);
    m_hoverIndex = QModelIndex();
    m_pressIndex = QModelIndex();

    m_items = countries;
    m_model->clear();
    for (int c = 0; c < m_items.size(); ++c)
    {
        const Item& country = m_items.at(c);
        QStandardItem* row = new QStandardItem();
        row->setData(c, COUNTRY_ROLE);
        row->setData(COUNTRY_ROW, CITY_ROLE);
        row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        if (country.message.isEmpty() == false)
        {
            QStandardItem* message = new QStandardItem();
            message->setData(c, COUNTRY_ROLE);
            message->setData(MESSAGE_ROW, CITY_ROLE);
            message->setFlags(Qt::ItemIsEnabled);
            row->appendRow(message);
        }
        for (int city = 0; city < country.cities.size() && country.message.isEmpty() == true; ++city)
        {
            QStandardItem* cityRow = new QStandardItem();
            cityRow->setData(c, COUNTRY_ROLE);
            cityRow->setData(city, CITY_ROLE);
            cityRow->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            row->appendRow(cityRow);
        }
        m_model->appendRow(row);
    }

    for (int c = 0; c < m_items.size(); ++c)
    {
        const Item& country = m_items.at(c);
        const bool open = m_open.contains(country.countryCode) == true
                       || (country.open == true && m_closed.contains(country.countryCode) == false);
        if (open == true)
        {
            setExpanded(m_model->index(c, 0), true);
        }
    }

    const QModelIndex selected = indexOf(m_selectedCode, m_selectedCity);
    if (selected.isValid() == true)
    {
        selectionModel()->setCurrentIndex(selected, QItemSelectionModel::ClearAndSelect);
    }
    verticalScrollBar()->setValue(scroll);
    setAnimated(animated);
    m_rebuilding = false;
    // Where the pointer already is.
    const QPoint pointer = viewport()->mapFromGlobal(QCursor::pos());
    if (viewport()->rect().contains(pointer) == true)
    {
        setHover(indexAt(pointer), pointer);
    }
}

void LocationList::forgetClosed()
{
    m_closed.clear();
}

void LocationList::openCountry(const QString& countryCode)
{
    m_open.insert(countryCode);
    m_closed.remove(countryCode);
    const QModelIndex index = indexOf(countryCode, QString());
    if (index.isValid() == true)
    {
        setExpanded(index, true);
    }
}

bool LocationList::showLocation(const QString& countryCode, const QString& city)
{
    const QModelIndex index = indexOf(countryCode, city);
    if (index.isValid() == false) return false;
    if (index.parent().isValid() == true)
    {
        openCountry(countryCode);
    }
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    scrollTo(index, QAbstractItemView::PositionAtCenter);
    return true;
}

void LocationList::jumpTo(const QString& countryCode)
{
    const QModelIndex index = indexOf(countryCode, QString());
    if (index.isValid() == false) return;
    // At once, so the list can scroll past its cities straight away.
    const bool animated = isAnimated();
    setAnimated(false);
    openCountry(countryCode);
    setAnimated(animated);
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    scrollTo(index, QAbstractItemView::PositionAtTop);
}

QString LocationList::countryAtTop() const
{
    QModelIndex index = indexAt(QPoint(0, 0));
    if (index.isValid() == false) return QString();
    if (index.parent().isValid() == true)
    {
        index = index.parent();
    }
    const int country = index.data(COUNTRY_ROLE).toInt();
    return country >= 0 && country < m_items.size() ? m_items.at(country).countryCode : QString();
}

void LocationList::setAction(const QString& text, const bool locked, const QString& lockedTip)
{
    m_actionText = text;
    m_actionLocked = locked;
    m_lockedTip = lockedTip;
    viewport()->update();
}

void LocationList::setColumns(const bool latency, const bool download)
{
    m_latencyColumn = latency;
    m_downloadColumn = download;
    // The titles are for the columns, and sorting by them.
    setHeaderHidden(latency == false && download == false);
    m_header->viewport()->update();
    viewport()->update();
}

void LocationList::setFavoritesShown(const bool shown)
{
    m_favoritesShown = shown;
    m_header->viewport()->update();
    viewport()->update();
}

void LocationList::setSort(const LocationSort::Key key, const Qt::SortOrder order)
{
    m_sortKey = key;
    m_sortOrder = order;
    m_header->viewport()->update();
}

const LocationList::Item* LocationList::itemAt(const QModelIndex& index) const
{
    if (index.isValid() == false) return nullptr;
    const int country = index.data(COUNTRY_ROLE).toInt();
    const int city = index.data(CITY_ROLE).toInt();
    if (country < 0 || country >= m_items.size() || city == MESSAGE_ROW) return nullptr;
    if (city == COUNTRY_ROW)
    {
        return &m_items.at(country);
    }
    const QList<Item>& cities = m_items.at(country).cities;
    return city < cities.size() ? &cities.at(city) : nullptr;
}

QString LocationList::messageAt(const QModelIndex& index) const
{
    if (index.isValid() == false || index.data(CITY_ROLE).toInt() != MESSAGE_ROW) return QString();
    const int country = index.data(COUNTRY_ROLE).toInt();
    return country >= 0 && country < m_items.size() ? m_items.at(country).message : QString();
}

QModelIndex LocationList::indexOf(const QString& countryCode, const QString& city) const
{
    if (countryCode.isEmpty() == true) return QModelIndex();
    for (int c = 0; c < m_items.size(); ++c)
    {
        if (m_items.at(c).countryCode.compare(countryCode, Qt::CaseInsensitive) != 0) continue;
        const QModelIndex country = m_model->index(c, 0);
        if (city.isEmpty() == true)
        {
            return country;
        }
        const QList<Item>& cities = m_items.at(c).cities;
        for (int i = 0; i < cities.size(); ++i)
        {
            if (cities.at(i).city.compare(city, Qt::CaseInsensitive) == 0)
            {
                return m_model->index(i, 0, country);
            }
        }
        return QModelIndex();
    }
    return QModelIndex();
}

LocationList::Part LocationList::partAt(const QModelIndex& index, const QPoint& pos) const
{
    const Item* item = itemAt(index);
    if (item == nullptr) return Part::None;
    const bool buttonShown = selectionModel()->isSelected(index) == true || index == m_hoverIndex;
    return m_delegate->partAt(visualRect(index), *item, font(), pos, buttonShown);
}

void LocationList::toggleCountry(const QModelIndex& index)
{
    if (m_model->hasChildren(index) == false) return;
    setExpanded(index, isExpanded(index) == false);
}

void LocationList::activate(const QModelIndex& index)
{
    const Item* item = itemAt(index);
    if (item == nullptr) return;
    if (m_actionLocked == true)
    {
        QToolTip::showText(viewport()->mapToGlobal(visualRect(index).center()), m_lockedTip, viewport());
        return;
    }
    emit activated(item->countryCode, item->city);
}

void LocationList::setHover(const QModelIndex& index, const QPoint& pos)
{
    m_hoverIndex = index;
    m_hoverPos = pos;
    const Part part = partAt(index, pos);
    const Item* item = itemAt(index);
    const bool opens = part == Part::Body && item != nullptr && item->city.isEmpty() == true
                    && m_model->hasChildren(index) == true;
    const bool clickable = part == Part::Action || part == Part::Star || part == Part::Chevron || opens == true;
    viewport()->setCursor(clickable == true ? Qt::PointingHandCursor : Qt::ArrowCursor);
    viewport()->update();
}

void LocationList::drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    // Everything is the delegate's: the Qt style would paint its own selection and hover.
    QStyleOptionViewItem row = option;
    row.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
    if (selectionModel()->isSelected(index) == true)
    {
        row.state |= QStyle::State_Selected;
    }
    if (index == m_hoverIndex)
    {
        row.state |= QStyle::State_MouseOver;
    }
    if (isExpanded(index) == true)
    {
        row.state |= QStyle::State_Open;
    }
    if (m_model->hasChildren(index) == true)
    {
        row.state |= QStyle::State_Children;
    }
    row.font = font();
    m_delegate->paint(painter, row, index);
}

void LocationList::drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const
{
    // The delegate draws the chevrons and the lines.
    Q_UNUSED(painter)
    Q_UNUSED(rect)
    Q_UNUSED(index)
}

void LocationList::mousePressEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();
    const QModelIndex index = indexAt(pos);
    m_pressIndex = QModelIndex();
    m_pressPart = Part::None;
    event->accept();
    // A right-click opens the menu (contextMenuEvent()) and leaves the selection alone.
    if (event->button() != Qt::LeftButton) return;
    setFocus(Qt::MouseFocusReason);
    if (itemAt(index) == nullptr) return;
    m_pressIndex = index;
    m_pressPart = partAt(index, pos);
    if (m_pressPart != Part::Star)
    {
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    }
}

void LocationList::mouseReleaseEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();
    const QModelIndex index = indexAt(pos);
    const Part pressed = m_pressPart;
    const bool same = m_pressIndex.isValid() == true && index == m_pressIndex && partAt(index, pos) == pressed;
    m_pressIndex = QModelIndex();
    m_pressPart = Part::None;
    event->accept();
    if (event->button() != Qt::LeftButton || same == false) return;

    const Item* item = itemAt(index);
    if (item == nullptr) return;
    switch (pressed)
    {
        case Part::Star:
            if (m_favoritesShown == true)
            {
                FavoritesManager::instance().toggle(item->countryCode, item->countryName, item->city);
            }
            break;

        case Part::Action:
            activate(index);
            break;

        default:
            if (item->city.isEmpty() == true)
            {
                toggleCountry(index);
            }
            break;
    }
}

void LocationList::mouseDoubleClickEvent(QMouseEvent* event)
{
    // The second click of a double-click does nothing more: a country opened
    // by the first stays open, and nothing connects.
    m_pressIndex = QModelIndex();
    m_pressPart = Part::None;
    event->accept();
}

void LocationList::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();
    setHover(indexAt(pos), pos);
    event->accept();
}

void LocationList::leaveEvent(QEvent* event)
{
    QTreeView::leaveEvent(event);
    setHover(QModelIndex(), QPoint());
}

void LocationList::keyPressEvent(QKeyEvent* event)
{
    const QModelIndex current = currentIndex();
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
    {
        activate(current);
        event->accept();
        return;
    }
    const Item* item = itemAt(current);
    if (event->key() == Qt::Key_Space && item != nullptr && item->city.isEmpty() == true)
    {
        toggleCountry(current);
        event->accept();
        return;
    }
    QTreeView::keyPressEvent(event);
}

void LocationList::contextMenuEvent(QContextMenuEvent* event)
{
    const Item* item = itemAt(indexAt(event->pos()));
    if (item == nullptr) return;
    // Copies: the menu, and what it starts, can rebuild the list and free the item.
    const QString countryCode = item->countryCode;
    const QString countryName = item->countryName;
    const QString city = item->city;
    emit menuRequested(countryCode, countryName, city, event->globalPos());
    event->accept();
}

void LocationList::changeEvent(QEvent* event)
{
    QTreeView::changeEvent(event);
    // The rows' colors follow the theme.
    if (event->type() == QEvent::PaletteChange)
    {
        viewport()->update();
        m_header->viewport()->update();
    }
}
