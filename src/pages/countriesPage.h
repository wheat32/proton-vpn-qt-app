#pragma once

#include <QList>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QString>
#include <QWidget>
#include <functional>
#include "../vpnManager.h"
#include "../rating/locationSort.h"
#include "../widgets/locationList.h"

class CountryIndex;
class GripSplitter;
class QAction;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;

// The Countries page: every country, each opening to its cities (see
// LocationList), with a search over both, feature and Favorites filters, and
// a choice of order. While the page is wide, a country index beside the list
// jumps to any of them. The cities come from the CLI's server list
// (ServerListCache) when it can be read, which has every country's at once,
// and otherwise from `protonvpn cities list`, a country at a time as it is
// opened.
class CountriesPage : public QWidget
{
    Q_OBJECT

public:
    // Connect: the Countries page, whose rows connect. Choose: the same list
    // in a dialog (the auto-connect server chooser), whose rows pick the
    // location instead (see locationChosen()), for any account.
    enum class Mode
    {
        Connect,
        Choose,
    };

    explicit CountriesPage(VpnManager* manager, QWidget* parent = nullptr, Mode mode = Mode::Connect);
    void refresh();
    // Choose mode: shows the countries the main Countries page last fetched
    // (fetching them when it has not yet), with `countryCode` and `city`
    // selected, or the local country open when `countryCode` is empty.
    void startChoosing(const QString& countryCode, const QString& city);
    // Set while the page sits beside the home page (MainWindow's split view):
    // it is then styled and spaced like the home page's quick settings.
    void setSplitView(bool split);
    // Favorites were turned on or off in the settings.
    void updateFavorites();

signals:
    void connectRequested(const QString& countryCode, const QString& city);
    // Choose mode's counterpart of connectRequested(); `city` is empty for
    // the country's fastest server.
    void locationChosen(const QString& countryCode, const QString& city);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // A country's cities as the CLI lists them: (city, features).
    using CityList = QList<QPair<QString, QString>>;

    // What the page shows: the loading message, the list, or the message that
    // the countries could not be loaded.
    enum class ListState
    {
        Loading,
        Ready,
        Failed,
    };

    VpnManager* m_manager;
    Mode        m_mode;
    QString     m_localCountryCode;
    // Selected once the countries, and then the country's cities, are in
    // (see startChoosing()).
    QString     m_initialCode;
    QString     m_initialCity;
    // The country first opened for the user, once.
    bool        m_openedFirst = false;

    ListState m_state = ListState::Loading;
    QMap<QString, QString> m_countries;   // name -> code
    QMap<QString, CityList> m_cityCache;  // code -> cities
    QSet<QString> m_pendingCityCodes;
    QSet<QString> m_failedCityCodes;

    bool m_splitView = false;
    bool m_filterP2P = false;
    bool m_filterSecureCore = false;
    bool m_filterTor = false;
    bool m_filterFavorites = false;
    bool m_portForwardingEnabled = false;
    bool m_isFreeUser = false;
    LocationSort::Key m_sortKey = LocationSort::Key::Name;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;

    QLabel*         m_title = nullptr;
    QPushButton*    m_measureBtn = nullptr;
    QToolButton*    m_refreshBtn = nullptr;
    QLineEdit*      m_searchEdit = nullptr;
    QAction*        m_searchIcon = nullptr;
    QPushButton*    m_chipP2P = nullptr;
    QPushButton*    m_chipSecureCore = nullptr;
    QPushButton*    m_chipTor = nullptr;
    QPushButton*    m_chipFavorites = nullptr;
    QLabel*         m_planNote = nullptr;
    QStackedWidget* m_stack = nullptr;
    // The index and the list, side by side.
    GripSplitter*   m_listSplitter = nullptr;
    QTimer*         m_indexSaveTimer = nullptr;
    CountryIndex*   m_index = nullptr;
    LocationList*   m_list = nullptr;
    // The list scrolls while jumping, which the index must not follow.
    bool            m_jumping = false;
    QWidget*        m_messagePage = nullptr;
    QLabel*         m_messageLabel = nullptr;
    QPushButton*    m_messageButton = nullptr;
    QTimer*         m_spinnerTimer = nullptr;
    int             m_spinnerFrame = 0;

    // Lists the countries again from what is known, for the search, the
    // filters and the order, keeping what is open and selected.
    void rebuild();
    // The rows for the list; `listed` is how many countries are in it, and
    // `latency` and `download` whether any row has that measurement.
    [[nodiscard]] QList<LocationList::Item> buildItems(int* listed, bool* latency, bool* download) const;
    // A row's measurements and their tooltips.
    void fillMeasurements(LocationList::Item& item, bool* latency, bool* download) const;
    [[nodiscard]] QString emptyText() const;

    void showLoading();
    void showFailed();
    // The message in place of the list, with a button when `button` is not empty.
    void showMessage(const QString& text, const QString& button);

    void onCountriesReady(const QMap<QString, QString>& countries);
    void onCountriesFetchFailed();
    void onCitiesReady(const QString& code, const CityList& cities);
    void onCitiesFetchFailed(const QString& code);
    void onServerListLoaded(bool ok);
    // A country was opened: its cities are fetched when they are not known.
    void onCountryOpened(const QString& code);
    // Follows port forwarding, which needs P2P servers (see the .cpp).
    void onSettingsRead(const QMap<QString, QString>& settings);
    // Shows the "Disable Port Forwarding?" confirmation dialog; onConfirm is
    // called if the user confirms.
    void showDisablePortForwardingDialog(const QString& bodyText, const std::function<void()>& onConfirm);

    void clearSearchAndFilters();
    // The chips show the filters that are on.
    void updateChips() const;
    [[nodiscard]] bool anyFilterActive() const;
    // The rows' button and the note above the list, for the account and the mode.
    void updateAction();
    void updateSearchIcon();
    // The country index: shown while the page is wide, and marking the
    // country the list has scrolled to.
    void updateIndexShown();
    // The width the user gave the index, or the width that fits its names,
    // within what the page leaves it.
    void applyIndexWidth();
    void followList();
    // The location being chosen from, or else the user's own country, opened once.
    void openInitialLocation();

    [[nodiscard]] bool isLocal(const QString& code) const;
    // Whether this account may pick a location to connect to. Picking one in
    // choose mode connects to nothing, so that is for any account.
    [[nodiscard]] bool isLocked() const;
    [[nodiscard]] QString lockedTooltip() const;
    // Connects to the location, or in choose mode picks it.
    void requestLocation(const QString& countryCode, const QString& city);
};
