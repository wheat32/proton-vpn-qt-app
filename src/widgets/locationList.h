#pragma once

#include <QList>
#include <QPersistentModelIndex>
#include <QPoint>
#include <QSet>
#include <QString>
#include <QTreeView>
#include "../rating/locationSort.h"

class LocationDelegate;
class LocationHeader;
class QStandardItemModel;

// The Countries page's list: the countries, each opening to its cities, in
// rows LocationDelegate draws. A row shows its location's latency and download
// speed while there is room for them, a star for Favorites, and on hover or
// once selected a button that connects there (in the auto-connect server
// chooser, that chooses it). A country's own row stands for its fastest
// server. Above the rows, once anything is measured, the columns' titles,
// which sort by them (LocationHeader).
class LocationList : public QTreeView
{
    Q_OBJECT

public:
    struct Item
    {
        QString countryCode;
        QString countryName;
        QString city;          // empty for a country
        QString title;
        QString subtitle;      // a country's second line
        QString features;      // a city's, as the CLI prints them: "P2P, Tor"
        QString latency;       // empty when not measured
        QString latencyTip;
        QString download;
        QString downloadTip;
        QString actionTip;
        QString connectedTip;  // set when the VPN is connected here: the server
        // A country's: whether the search found it by its cities, which opens
        // it, and a line shown in place of its cities while they load or when
        // they could not be.
        bool open = false;
        QString message;
        QList<Item> cities;
    };

    // The parts of a row a click or a tooltip can be about.
    enum class Part
    {
        None,
        Body,
        Chevron,
        Star,
        Action,
        Latency,
        Download,
        Connected,
        Feature,
    };

    explicit LocationList(QWidget* parent = nullptr);

    // Shows these countries, keeping which are open, the selection and the
    // scroll position.
    void setItems(const QList<Item>& countries);
    // The search changed: a country it found by its cities opens again even
    // if the user had closed it.
    void forgetClosed();
    // Opens a country, as if the user had.
    void openCountry(const QString& countryCode);
    // Selects a location, opening its country, and scrolls to it. False when
    // it is not listed.
    bool showLocation(const QString& countryCode, const QString& city);
    // Opens and selects a country, and scrolls it to the top.
    void jumpTo(const QString& countryCode);
    // The country whose row or cities are at the top of the view.
    [[nodiscard]] QString countryAtTop() const;

    // The rows' button: "Connect" or "Choose". A locked one is shown but does
    // nothing, and its tooltip says why.
    void setAction(const QString& text, bool locked, const QString& lockedTip);
    // Which columns there are anything in; they show while there is room.
    void setColumns(bool latency, bool download);
    void setFavoritesShown(bool shown);
    // The order the rows are in, which the titles show.
    void setSort(LocationSort::Key key, Qt::SortOrder order);

    // For the delegate.
    [[nodiscard]] const Item* itemAt(const QModelIndex& index) const;
    // A message row's text; empty for any other row.
    [[nodiscard]] QString messageAt(const QModelIndex& index) const;
    [[nodiscard]] const QString& actionText() const { return m_actionText; }
    [[nodiscard]] bool actionLocked() const { return m_actionLocked; }
    [[nodiscard]] const QString& lockedTip() const { return m_lockedTip; }
    [[nodiscard]] bool latencyColumn() const { return m_latencyColumn; }
    [[nodiscard]] bool downloadColumn() const { return m_downloadColumn; }
    [[nodiscard]] bool favoritesShown() const { return m_favoritesShown; }
    [[nodiscard]] LocationSort::Key sortKey() const { return m_sortKey; }
    [[nodiscard]] Qt::SortOrder sortOrder() const { return m_sortOrder; }
    [[nodiscard]] QPoint hoverPos() const { return m_hoverPos; }
    [[nodiscard]] LocationDelegate* delegate() const { return m_delegate; }

signals:
    // The row's button, or Enter: connect to (or choose) the location; an
    // empty city is the country's fastest server.
    void activated(const QString& countryCode, const QString& city);
    // The user opened a country, which may need its cities fetched.
    void countryOpened(const QString& countryCode);
    void menuRequested(const QString& countryCode, const QString& countryName, const QString& city,
                       const QPoint& globalPos);
    // A column's title was clicked.
    void sortRequested(LocationSort::Key key);

protected:
    void drawRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void drawBranches(QPainter* painter, const QRect& rect, const QModelIndex& index) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    QStandardItemModel* m_model;
    LocationDelegate* m_delegate;
    LocationHeader* m_header;
    QList<Item> m_items;

    // Countries the user opened, and ones the search opened that the user closed.
    QSet<QString> m_open;
    QSet<QString> m_closed;
    // The selection, kept through a rebuild.
    QString m_selectedCode;
    QString m_selectedCity;
    bool m_rebuilding = false;

    QString m_actionText;
    bool m_actionLocked = false;
    QString m_lockedTip;
    bool m_latencyColumn = false;
    bool m_downloadColumn = false;
    bool m_favoritesShown = true;
    LocationSort::Key m_sortKey = LocationSort::Key::Name;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    QPersistentModelIndex m_hoverIndex;
    QPoint m_hoverPos;
    QPersistentModelIndex m_pressIndex;
    Part m_pressPart = Part::None;

    [[nodiscard]] QModelIndex indexOf(const QString& countryCode, const QString& city) const;
    [[nodiscard]] Part partAt(const QModelIndex& index, const QPoint& pos) const;
    void toggleCountry(const QModelIndex& index);
    void activate(const QModelIndex& index);
    void setHover(const QModelIndex& index, const QPoint& pos);
};
