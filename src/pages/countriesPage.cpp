#include "countriesPage.h"
#include "locationCatalog.h"
#include "../appConfig.h"
#include "../favoritesManager.h"
#include "../geoUtils.h"
#include "../themeManager.h"
#include "../uiHelpers.h"
#include "../cli/serverFilters.h"
#include "../cli/serverListCache.h"
#include "../cli/statusMonitor.h"
#include "../dialogs/measureDialog.h"
#include "../rating/ratingFormat.h"
#include "../rating/ratingStore.h"
#include "../rating/relativeTime.h"
#include "../widgets/countryIndex.h"
#include "../widgets/gripSplitter.h"
#include "../widgets/pixmapCache.h"
#include "../widgets/serverContextMenu.h"

#include <QAction>
#include <QDateTime>
#include <QDialog>
#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <optional>

namespace
{
// The loading message's spinner.
constexpr int SPINNER_INTERVAL_MS = 200;

// Margins around the page on its own, and beside the home page, where they
// mirror the quick settings on the other side: as far from the window's edge,
// and with the title level with theirs.
constexpr int PAGE_MARGIN         = 16;
constexpr int SPLIT_SIDE_MARGIN   = 20;
constexpr int SPLIT_TOP_MARGIN    = 18;
constexpr int SPLIT_BOTTOM_MARGIN = 24;
// Style property style.qss selects the split view look by.
constexpr const char* SPLIT_VIEW_PROPERTY = "splitView";

// The country index beside the list: how wide the page must be for it, the
// least either side can be dragged to (the list keeping room for both
// measurement columns), and the share of the page the index takes at most
// when it is as wide as its names.
constexpr int INDEX_MIN_PAGE_WIDTH = 820;
constexpr int INDEX_MIN_WIDTH      = 200;
constexpr int LIST_MIN_WIDTH       = 420;
constexpr int INDEX_FIT_PAGE_PARTS = 4;
// A drag is saved once it settles.
constexpr int INDEX_SAVE_DELAY_MS  = 500;

// Between the page's rows (title, search, filters, list), between the
// controls in a row, and the header buttons' height.
constexpr int PAGE_SPACING     = 10;
constexpr int CONTROL_SPACING  = 8;
constexpr int CHIP_SPACING     = 6;
constexpr int HEADER_BUTTON_H  = 30;
// The message in place of the list: the room above it, and between it and its button.
constexpr int MESSAGE_TOP_MARGIN = 40;
constexpr int MESSAGE_SPACING    = 12;

// The magnifying glass in the search field: its size, and its lens and handle.
constexpr int   SEARCH_ICON      = 16;
constexpr qreal SEARCH_LENS_X    = 2.5;
constexpr qreal SEARCH_LENS_Y    = 2.5;
constexpr qreal SEARCH_LENS_D    = 8.5;
constexpr qreal SEARCH_HANDLE_X  = 10.0;
constexpr qreal SEARCH_HANDLE_Y  = 10.0;
constexpr qreal SEARCH_HANDLE_END = 13.5;
constexpr qreal SEARCH_PEN       = 1.6;
constexpr QColor SEARCH_ON_DARK(0x99, 0x99, 0xbb);
constexpr QColor SEARCH_ON_LIGHT(0x5a, 0x5a, 0x7a);

// The "Disable Port Forwarding?" dialog: it is never narrower than its
// minimum, nor than its two equally wide buttons need.
constexpr int PF_DIALOG_SPACING        = 16;
constexpr int PF_DIALOG_MARGIN         = 24;
constexpr int PF_DIALOG_BOTTOM_MARGIN  = 20;
constexpr int PF_DIALOG_BUTTON_SPACING = 8;
constexpr int PF_DIALOG_BUTTON_COUNT   = 2;
constexpr int PF_DIALOG_MIN_WIDTH      = 420;

QIcon searchIcon(const QColor& color)
{
    QPixmap pixmap = blankPixmap(QSizeF(SEARCH_ICON, SEARCH_ICON), qGuiApp->devicePixelRatio());
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, SEARCH_PEN, Qt::SolidLine, Qt::RoundCap));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QRectF(SEARCH_LENS_X, SEARCH_LENS_Y, SEARCH_LENS_D, SEARCH_LENS_D));
    painter.drawLine(QPointF(SEARCH_HANDLE_X, SEARCH_HANDLE_Y), QPointF(SEARCH_HANDLE_END, SEARCH_HANDLE_END));
    painter.end();
    return QIcon(pixmap);
}

// What a measurement's tooltip says: what it is, when it was measured, and
// what it stands for.
QString measurementTip(const QString& what, const std::optional<RatingStore::Reading>& reading)
{
    if (reading.has_value() == false)
    {
        return QCoreApplication::translate("CountriesPage", "%1: not measured yet").arg(what);
    }
    QString tip = QCoreApplication::translate("CountriesPage", "%1, measured %2 (%3)")
                      .arg(what, RelativeTime::describe(reading->measuredAt, QDateTime::currentDateTimeUtc()),
                           RelativeTime::exact(reading->measuredAt));
    if (reading->count > 1)
    {
        tip += QLatin1Char('\n')
             + QCoreApplication::translate("CountriesPage", "The median of %Ln servers", nullptr, reading->count);
    }
    else if (reading->server.isEmpty() == false)
    {
        tip += QLatin1Char('\n') + QCoreApplication::translate("CountriesPage", "Through %1").arg(reading->server);
    }
    return tip;
}

std::optional<double> valueOf(const std::optional<RatingStore::Reading>& reading)
{
    return reading.has_value() == true ? std::optional<double>(reading->value) : std::nullopt;
}

QString cityCount(const int count)
{
    return count == 1 ? QCoreApplication::translate("CountriesPage", "1 city")
                      : QCoreApplication::translate("CountriesPage", "%Ln cities", nullptr, count);
}
} // namespace

// ============================================================
// Constructor
// ============================================================
CountriesPage::CountriesPage(VpnManager* manager, QWidget* parent, const Mode mode)
    : QWidget(parent), m_manager(manager), m_mode(mode), m_localCountryCode(GeoUtils::detectUserCountry())
{
    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    layout->setSpacing(PAGE_SPACING);

    //  Title, and in the page of its own, measuring every server's latency
    QHBoxLayout* header = new QHBoxLayout();
    header->setSpacing(CONTROL_SPACING);
    m_title = new QLabel(tr("Countries"), this);
    m_title->setObjectName(QStringLiteral("sectionTitle"));
    header->addWidget(m_title, 1);
    if (m_mode == Mode::Connect)
    {
        m_measureBtn = new QPushButton(tr("Measure Latency"), this);
        m_measureBtn->setObjectName(QStringLiteral("secondaryButton"));
        m_measureBtn->setFixedHeight(HEADER_BUTTON_H);
        m_measureBtn->setCursor(Qt::PointingHandCursor);
        m_measureBtn->setToolTip(tr("Measure how quickly every server answers. It takes a few seconds, "
                                    "with the VPN off."));
        connect(m_measureBtn, &QPushButton::clicked, this, [this]()
        {
            MeasureDialog::run(m_manager, ServerRater::Kind::Latency, QString(), QString(), window());
        });
        header->addWidget(m_measureBtn);
    }
    m_refreshBtn = new QToolButton(this);
    m_refreshBtn->setObjectName(QStringLiteral("refreshButton"));
    m_refreshBtn->setText(QStringLiteral("↻"));
    m_refreshBtn->setToolTip(tr("Refresh"));
    m_refreshBtn->setFixedSize(HEADER_BUTTON_H, HEADER_BUTTON_H);
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(m_refreshBtn, &QToolButton::clicked, this, &CountriesPage::refresh);
    header->addWidget(m_refreshBtn);
    layout->addLayout(header);

    //  Search
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("inputField"));
    m_searchEdit->setPlaceholderText(tr("Search countries and cities"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchIcon = m_searchEdit->addAction(QIcon(), QLineEdit::LeadingPosition);
    updateSearchIcon();
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this]()
    {
        // Countries the new search finds by their cities open, even ones closed before.
        m_list->forgetClosed();
        rebuild();
    });
    layout->addWidget(m_searchEdit);

    //  Filters
    QHBoxLayout* chips = new QHBoxLayout();
    chips->setSpacing(CHIP_SPACING);
    const auto makeChip = [this, chips](const QString& text, const QString& tip)
    {
        QPushButton* chip = new QPushButton(text, this);
        chip->setObjectName(QStringLiteral("filterChip"));
        chip->setCheckable(true);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setToolTip(tip);
        chips->addWidget(chip);
        return chip;
    };
    m_chipP2P = makeChip(tr("P2P"), tr("Only cities with P2P servers"));
    m_chipSecureCore = makeChip(tr("Secure Core"), tr("Only cities with Secure Core servers"));
    m_chipTor = makeChip(tr("Tor"), tr("Only cities with Tor servers"));
    m_chipFavorites = makeChip(tr("Favorites"), tr("Only your favorites"));
    chips->addStretch();
    layout->addLayout(chips);

    connect(m_chipP2P, &QPushButton::clicked, this, [this](const bool checked)
    {
        if (checked == false && m_portForwardingEnabled == true)
        {
            // Stays on until port forwarding is off.
            m_chipP2P->setChecked(true);
            showDisablePortForwardingDialog(
                tr("The <b>P2P</b> filter is on because <b>Port Forwarding</b> is enabled in your settings.<br><br>"
                   "To turn off this filter you need to disable Port Forwarding. Would you like to do that?"),
                [this]()
                {
                    m_portForwardingEnabled = false;
                    m_filterP2P = false;
                    updateChips();
                    rebuild();
                });
            return;
        }
        m_filterP2P = checked;
        rebuild();
    });
    connect(m_chipSecureCore, &QPushButton::clicked, this, [this](const bool checked)
    {
        m_filterSecureCore = checked;
        rebuild();
    });
    connect(m_chipTor, &QPushButton::clicked, this, [this](const bool checked)
    {
        m_filterTor = checked;
        rebuild();
    });
    connect(m_chipFavorites, &QPushButton::clicked, this, [this](const bool checked)
    {
        m_filterFavorites = checked;
        rebuild();
    });

    //  What a Free account cannot do here
    m_planNote = new QLabel(this);
    m_planNote->setObjectName(QStringLiteral("infoLabel"));
    m_planNote->setWordWrap(true);
    m_planNote->setText(tr("Choosing a country or city needs Proton VPN Plus. On the free plan, Proton chooses "
                           "the server for you."));
    layout->addWidget(m_planNote);

    //  The list, or a message in its place
    m_stack = new QStackedWidget(this);
    m_listSplitter = new GripSplitter(m_stack);
    m_listSplitter->setChildrenCollapsible(false);
    m_index = new CountryIndex(m_listSplitter);
    m_index->setMinimumWidth(INDEX_MIN_WIDTH);
    m_index->hide();
    m_listSplitter->addWidget(m_index);
    m_list = new LocationList(m_listSplitter);
    m_listSplitter->addWidget(m_list);
    // The list takes what the page gains or loses; the index keeps its width.
    m_listSplitter->setStretchFactor(0, 0);
    m_listSplitter->setStretchFactor(1, 1);
    m_stack->addWidget(m_listSplitter);
    // Sized whenever the splitter is: it is laid out only while it is the page showing.
    m_listSplitter->installEventFilter(this);

    m_indexSaveTimer = new QTimer(this);
    m_indexSaveTimer->setSingleShot(true);
    m_indexSaveTimer->setInterval(INDEX_SAVE_DELAY_MS);
    connect(m_indexSaveTimer, &QTimer::timeout, this, [this]()
    {
        if (m_index->isHidden() == true) return;
        AppConfig::instance().setCountryIndexWidth(m_listSplitter->sizes().constFirst());
    });
    connect(m_listSplitter, &QSplitter::splitterMoved, m_indexSaveTimer, qOverload<>(&QTimer::start));
    // Double-clicking the divider sizes the index to its names again.
    connect(m_listSplitter, &GripSplitter::handleDoubleClicked, this, [this]()
    {
        m_indexSaveTimer->stop();
        AppConfig::instance().setCountryIndexWidth(AppConfig::COUNTRY_INDEX_FIT);
        applyIndexWidth();
    });
    m_messagePage = new QWidget(m_stack);
    QVBoxLayout* messageLayout = new QVBoxLayout(m_messagePage);
    messageLayout->setContentsMargins(0, MESSAGE_TOP_MARGIN, 0, 0);
    messageLayout->setSpacing(MESSAGE_SPACING);
    m_messageLabel = new QLabel(m_messagePage);
    m_messageLabel->setObjectName(QStringLiteral("infoLabel"));
    m_messageLabel->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_messageLabel->setWordWrap(true);
    messageLayout->addWidget(m_messageLabel);
    m_messageButton = new QPushButton(m_messagePage);
    m_messageButton->setObjectName(QStringLiteral("secondaryButton"));
    m_messageButton->setCursor(Qt::PointingHandCursor);
    connect(m_messageButton, &QPushButton::clicked, this, [this]()
    {
        if (m_state == ListState::Failed)
        {
            refresh();
            return;
        }
        clearSearchAndFilters();
    });
    messageLayout->addWidget(m_messageButton, 0, Qt::AlignHCenter);
    messageLayout->addStretch();
    m_stack->addWidget(m_messagePage);
    layout->addWidget(m_stack, 1);

    connect(m_list, &LocationList::activated, this, &CountriesPage::requestLocation);
    connect(m_list, &LocationList::countryOpened, this, &CountriesPage::onCountryOpened);
    connect(m_list->verticalScrollBar(), &QScrollBar::valueChanged, this, &CountriesPage::followList);
    connect(m_index, &CountryIndex::countryPicked, this, [this](const QString& code)
    {
        m_jumping = true;
        m_list->jumpTo(code);
        m_jumping = false;
        // Near the end the list cannot scroll it to the top, so the index is told.
        m_index->follow(code);
    });
    // A column's title sorts by it, best first; clicked again, the other way.
    connect(m_list, &LocationList::sortRequested, this, [this](const LocationSort::Key key)
    {
        if (key == m_sortKey)
        {
            m_sortOrder = m_sortOrder == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder;
        }
        else
        {
            m_sortKey = key;
            m_sortOrder = LocationSort::firstOrder(key);
        }
        m_list->setSort(m_sortKey, m_sortOrder);
        rebuild();
    });
    connect(m_list, &LocationList::menuRequested, this,
            [this](const QString& code, const QString& countryName, const QString& city, const QPoint& globalPos)
            {
                ServerContextMenu::exec(m_manager, code, countryName, city, globalPos, window());
            });

    m_spinnerTimer = new QTimer(this);
    m_spinnerTimer->setInterval(SPINNER_INTERVAL_MS);
    connect(m_spinnerTimer, &QTimer::timeout, this, [this]()
    {
        m_spinnerFrame = (m_spinnerFrame + 1) % kSpinnerFrameCount;
        m_messageLabel->setText(tr("%1 Loading countries…").arg(QString::fromUtf8(kSpinnerFrames[m_spinnerFrame])));
    });

    //  What the list follows
    connect(m_manager, &VpnManager::countriesReady, this, &CountriesPage::onCountriesReady);
    connect(m_manager, &VpnManager::countriesFetchFailed, this, &CountriesPage::onCountriesFetchFailed);
    connect(m_manager, &VpnManager::citiesReady, this, &CountriesPage::onCitiesReady);
    connect(m_manager, &VpnManager::citiesFetchFailed, this, &CountriesPage::onCitiesFetchFailed);
    connect(&ServerListCache::instance(), &ServerListCache::loaded, this, &CountriesPage::onServerListLoaded);
    // The manager re-reads the settings at sign-in and after every change, so
    // this also follows port forwarding being toggled from the Settings page.
    connect(m_manager, &VpnManager::settingsReady, this, &CountriesPage::onSettingsRead);
    connect(m_manager, &VpnManager::accountTypeReady, this, [this](const AccountType type)
    {
        m_isFreeUser = type == AccountType::Free;
        updateAction();
    });
    // Which row says "Connected". After a connect the app made, the server
    // is only known a status poll after the Connected state.
    connect(m_manager, &VpnManager::connectionStateChanged, this, &CountriesPage::rebuild);
    connect(m_manager, &VpnManager::connectedServerLearned, this, &CountriesPage::rebuild);
    connect(&RatingStore::instance(), &RatingStore::changed, this, &CountriesPage::rebuild);
    connect(&FavoritesManager::instance(), &FavoritesManager::changed, this, [this]()
    {
        // Otherwise the list redraws its stars itself.
        if (m_filterFavorites == true)
        {
            rebuild();
        }
    });

    m_isFreeUser = m_manager->accountType() == AccountType::Free;
    updateAction();
    updateFavorites();
    updateChips();
    showLoading();
    // Seed the initial port-forwarding state.
    onSettingsRead(m_manager->settings());
}

void CountriesPage::setSplitView(const bool split)
{
    if (m_splitView == split) return;
    m_splitView = split;
    setProperty(SPLIT_VIEW_PROPERTY, split);
    if (split == true)
    {
        layout()->setContentsMargins(SPLIT_SIDE_MARGIN, SPLIT_TOP_MARGIN, PAGE_MARGIN, SPLIT_BOTTOM_MARGIN);
    }
    else
    {
        layout()->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    }
    // The style rules hang off this page's property, and Qt only applies a
    // changed rule to a widget when it is polished again.
    const QList<QWidget*> widgets = findChildren<QWidget*>();
    for (QWidget* widget : widgets)
    {
        style()->unpolish(widget);
        style()->polish(widget);
    }
    updateIndexShown();
}

void CountriesPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateIndexShown();
}

bool CountriesPage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_listSplitter && event->type() == QEvent::Resize)
    {
        applyIndexWidth();
    }
    return QWidget::eventFilter(watched, event);
}

void CountriesPage::updateIndexShown()
{
    const bool shown = m_splitView == false && width() >= INDEX_MIN_PAGE_WIDTH;
    m_list->setMinimumWidth(shown == true ? LIST_MIN_WIDTH : 0);
    if (m_index->isHidden() == shown)
    {
        m_index->setVisible(shown);
        followList();
    }
    applyIndexWidth();
}

void CountriesPage::applyIndexWidth()
{
    // Not in the middle of a drag that has yet to be saved.
    if (m_index->isHidden() == true || m_indexSaveTimer->isActive() == true) return;
    const int total = m_listSplitter->width() - m_listSplitter->handleWidth();
    if (total <= INDEX_MIN_WIDTH + LIST_MIN_WIDTH) return;
    int wanted = AppConfig::instance().countryIndexWidth();
    if (wanted == AppConfig::COUNTRY_INDEX_FIT)
    {
        wanted = std::min(m_index->fittingWidth(m_countries.keys()), width() / INDEX_FIT_PAGE_PARTS);
    }
    wanted = std::clamp(wanted, INDEX_MIN_WIDTH, total - LIST_MIN_WIDTH);
    m_listSplitter->setSizes({wanted, total - wanted});
}

void CountriesPage::followList()
{
    // isHidden(), not isVisible(): it follows while the page itself is out of sight too.
    if (m_jumping == true || m_index->isHidden() == true) return;
    m_index->follow(m_list->countryAtTop());
}

void CountriesPage::updateFavorites()
{
    const bool enabled = AppConfig::instance().favoritesEnabled();
    m_list->setFavoritesShown(enabled);
    m_chipFavorites->setVisible(enabled);
    if (enabled == false && m_filterFavorites == true)
    {
        m_filterFavorites = false;
        updateChips();
        rebuild();
    }
}

void CountriesPage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
    {
        updateSearchIcon();
    }
}

void CountriesPage::updateSearchIcon()
{
    m_searchIcon->setIcon(searchIcon(ThemeManager::isDark() == true ? SEARCH_ON_DARK : SEARCH_ON_LIGHT));
}

// ============================================================
// Loading
// ============================================================
void CountriesPage::refresh()
{
    m_countries.clear();
    m_cityCache.clear();
    m_pendingCityCodes.clear();
    m_failedCityCodes.clear();
    showLoading();
    m_manager->fetchCountries();
    ServerListCache::instance().reload();
}

void CountriesPage::startChoosing(const QString& countryCode, const QString& city)
{
    m_initialCode = countryCode;
    m_initialCity = city;
    if (m_manager->countries().isEmpty() == true)
    {
        refresh();
        return;
    }
    // From the main Countries page's last fetch.
    m_cityCache = m_manager->cities();
    onCountriesReady(m_manager->countries());
}

void CountriesPage::showLoading()
{
    m_state = ListState::Loading;
    m_refreshBtn->setEnabled(false);
    m_title->setText(tr("Countries"));
    m_spinnerFrame = 0;
    showMessage(tr("%1 Loading countries…").arg(QString::fromUtf8(kSpinnerFrames[0])), QString());
    m_spinnerTimer->start();
}

void CountriesPage::showFailed()
{
    m_state = ListState::Failed;
    m_spinnerTimer->stop();
    m_refreshBtn->setEnabled(true);
    showMessage(tr("The countries could not be loaded."), tr("Try Again"));
}

void CountriesPage::showMessage(const QString& text, const QString& button)
{
    m_messageLabel->setText(text);
    m_messageButton->setText(button);
    m_messageButton->setVisible(button.isEmpty() == false);
    m_stack->setCurrentWidget(m_messagePage);
}

void CountriesPage::onCountriesReady(const QMap<QString, QString>& countries)
{
    m_spinnerTimer->stop();
    m_state = ListState::Ready;
    m_countries = countries;
    m_refreshBtn->setEnabled(true);
    // As wide as the names now in it.
    applyIndexWidth();
    // Every country's cities at once, when the CLI's server list can be read.
    const ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == true)
    {
        onServerListLoaded(true);
        return;
    }
    ServerListCache::instance().reload();
    rebuild();
}

// A list that is showing keeps showing: the failure is only news to a page
// that was waiting for this fetch.
void CountriesPage::onCountriesFetchFailed()
{
    if (m_state != ListState::Loading) return;
    showFailed();
}

void CountriesPage::onServerListLoaded(const bool ok)
{
    const ServerListCache& cache = ServerListCache::instance();
    if (ok == false || cache.hasServers() == false || m_state != ListState::Ready) return;
    const QMap<QString, CityList> cities = LocationCatalog::citiesFromServers(cache.servers());
    for (auto it = cities.constBegin(); it != cities.constEnd(); ++it)
    {
        m_cityCache.insert(it.key(), it.value());
        m_pendingCityCodes.remove(it.key());
        m_failedCityCodes.remove(it.key());
    }
    rebuild();
}

void CountriesPage::onCitiesReady(const QString& code, const CityList& cities)
{
    m_cityCache.insert(code, cities);
    m_pendingCityCodes.remove(code);
    m_failedCityCodes.remove(code);
    if (m_state != ListState::Ready) return;
    rebuild();
}

void CountriesPage::onCitiesFetchFailed(const QString& code)
{
    m_pendingCityCodes.remove(code);
    if (m_cityCache.contains(code) == true) return;
    m_failedCityCodes.insert(code);
    if (m_state != ListState::Ready) return;
    rebuild();
}

void CountriesPage::onCountryOpened(const QString& code)
{
    if (m_cityCache.contains(code) == true || m_pendingCityCodes.contains(code) == true) return;
    // Opening it again is how a failed fetch is tried again.
    m_failedCityCodes.remove(code);
    m_pendingCityCodes.insert(code);
    m_manager->fetchCities(code);
    // After the list has finished opening it: a failed country's message changes to the loading one.
    QMetaObject::invokeMethod(this, &CountriesPage::rebuild, Qt::QueuedConnection);
}

// ============================================================
// The list
// ============================================================
void CountriesPage::rebuild()
{
    if (m_state != ListState::Ready) return;

    int listed = 0;
    bool latency = false;
    bool download = false;
    const QList<LocationList::Item> items = buildItems(&listed, &latency, &download);
    m_title->setText(tr("Countries (%1)").arg(listed));
    m_list->setColumns(latency, download);
    m_list->setItems(items);
    if (items.isEmpty() == true)
    {
        showMessage(emptyText(), tr("Clear Search and Filters"));
        return;
    }
    m_stack->setCurrentWidget(m_listSplitter);

    QList<CountryIndex::Country> countries;
    countries.reserve(items.size());
    for (const LocationList::Item& item : items)
    {
        countries.append({item.countryCode, item.title});
    }
    m_index->setCountries(countries);
    openInitialLocation();
    followList();
}

void CountriesPage::openInitialLocation()
{
    if (m_initialCode.isEmpty() == false)
    {
        if (m_list->showLocation(m_initialCode, m_initialCity) == true)
        {
            m_initialCode.clear();
            m_initialCity.clear();
        }
        else if (m_openedFirst == false)
        {
            // Its cities are fetched as it opens; the city is selected once they are in.
            m_openedFirst = true;
            m_list->openCountry(m_initialCode);
        }
        return;
    }
    if (m_openedFirst == false && m_localCountryCode.isEmpty() == false)
    {
        m_openedFirst = true;
        m_list->openCountry(m_localCountryCode.toUpper());
    }
}

QList<LocationList::Item> CountriesPage::buildItems(int* listed, bool* latency, bool* download) const
{
    const RatingStore& store = RatingStore::instance();
    QList<LocationCatalog::Country> countries;
    countries.reserve(m_countries.size());
    for (auto it = m_countries.constBegin(); it != m_countries.constEnd(); ++it)
    {
        const QString& code = it.value();
        LocationCatalog::Country country;
        country.code = code;
        country.name = GeoUtils::countryName(code, it.key());
        country.local = isLocal(code);
        country.citiesKnown = m_cityCache.contains(code);
        country.latency = valueOf(store.latencyAt(code, QString()));
        country.download = valueOf(store.downloadAt(code, QString()));
        for (const auto& [city, features] : m_cityCache.value(code))
        {
            country.cities.append({.name = city,
                                   .title = GeoUtils::cityWithRegion(code, city),
                                   .features = features,
                                   .latency = valueOf(store.latencyAt(code, city)),
                                   .download = valueOf(store.downloadAt(code, city))});
        }
        countries.append(country);
    }

    const LocationCatalog::Filters filters = {.search = m_searchEdit->text(),
                                              .p2p = m_filterP2P,
                                              .secureCore = m_filterSecureCore,
                                              .tor = m_filterTor,
                                              .favoritesOnly = m_filterFavorites};
    const FavoritesManager& favorites = FavoritesManager::instance();
    const QList<LocationCatalog::Listed> found = LocationCatalog::list(
        countries, filters,
        [&favorites](const QString& code, const QString& city)
        {
            return favorites.isFavorite(code, city);
        },
        m_sortKey, m_sortOrder);

    // Where the VPN is connected, to mark the row.
    const QString status = m_manager->connectedServer();
    const bool connected = m_manager->currentState() == VpnState::Connected;
    const QString connectedCode = connected == true ? StatusMonitor::parseCountryFromServer(status) : QString();
    const QString connectedCity = StatusMonitor::parseCityFromServer(status);
    const QString connectedTip = tr("Connected to %1").arg(StatusMonitor::parseServerName(status));
    const bool choosing = m_mode == Mode::Choose;

    *listed = static_cast<int>(found.size());
    *latency = false;
    *download = false;
    QList<LocationList::Item> items;
    items.reserve(found.size());
    for (const LocationCatalog::Listed& entry : found)
    {
        const LocationCatalog::Country& country = countries.at(entry.country);
        const bool here = connectedCode.compare(country.code, Qt::CaseInsensitive) == 0;
        LocationList::Item item;
        item.countryCode = country.code;
        item.countryName = country.name;
        item.title = country.name;
        QStringList subtitle;
        if (country.local == true)
        {
            subtitle << tr("Your country");
        }
        if (country.citiesKnown == true)
        {
            subtitle << cityCount(static_cast<int>(country.cities.size()));
        }
        item.subtitle = subtitle.join(QStringLiteral(" · "));
        item.actionTip = choosing == true ? tr("Choose the fastest server in %1").arg(country.name)
                                          : tr("Connect to the fastest server in %1").arg(country.name);
        item.connectedTip = here == true ? connectedTip : QString();
        item.open = entry.foundByCity;
        fillMeasurements(item, latency, download);
        if (country.citiesKnown == false)
        {
            item.message = m_failedCityCodes.contains(country.code) == true
                ? tr("The cities could not be loaded. Close the country and open it again to try again.")
                : tr("Loading cities…");
        }
        for (const int index : entry.cities)
        {
            const LocationCatalog::City& city = country.cities.at(index);
            LocationList::Item cityItem;
            cityItem.countryCode = country.code;
            cityItem.countryName = country.name;
            cityItem.city = city.name;
            cityItem.title = city.title;
            cityItem.features = city.features;
            cityItem.actionTip = choosing == true ? tr("Choose %1, %2").arg(country.name, city.title)
                                                  : tr("Connect to %1, %2").arg(country.name, city.title);
            cityItem.connectedTip = here == true && connectedCity.compare(city.name, Qt::CaseInsensitive) == 0
                ? connectedTip
                : QString();
            fillMeasurements(cityItem, latency, download);
            item.cities.append(cityItem);
        }
        items.append(item);
    }
    return items;
}

void CountriesPage::fillMeasurements(LocationList::Item& item, bool* latency, bool* download) const
{
    const RatingStore& store = RatingStore::instance();
    const std::optional<RatingStore::Reading> latencyReading = store.latencyAt(item.countryCode, item.city);
    const std::optional<RatingStore::Reading> downloadReading = store.downloadAt(item.countryCode, item.city);
    if (latencyReading.has_value() == true)
    {
        item.latency = RatingFormat::latency(latencyReading->value);
        *latency = true;
    }
    if (downloadReading.has_value() == true)
    {
        item.download = RatingFormat::download(downloadReading->value);
        *download = true;
    }
    item.latencyTip = measurementTip(tr("Latency"), latencyReading);
    item.downloadTip = measurementTip(tr("Download speed"), downloadReading);
}

QString CountriesPage::emptyText() const
{
    if (m_filterFavorites == true && FavoritesManager::instance().hasAnyEntries() == false)
    {
        return tr("You have no favorites yet. Add one with the star on a country or city.");
    }
    const QString search = m_searchEdit->text().trimmed();
    if (search.isEmpty() == false)
    {
        return anyFilterActive() == true ? tr("Nothing matches “%1” with the selected filters.").arg(search)
                                         : tr("No country or city matches “%1”.").arg(search);
    }
    return tr("No countries match the selected filters.");
}

// ============================================================
// Filters
// ============================================================
bool CountriesPage::anyFilterActive() const
{
    return m_filterP2P == true || m_filterSecureCore == true || m_filterTor == true || m_filterFavorites == true;
}

void CountriesPage::updateChips() const
{
    m_chipP2P->setChecked(m_filterP2P);
    m_chipSecureCore->setChecked(m_filterSecureCore);
    m_chipTor->setChecked(m_filterTor);
    m_chipFavorites->setChecked(m_filterFavorites);
}

void CountriesPage::clearSearchAndFilters()
{
    // P2P stays on while port forwarding is.
    m_filterP2P = m_portForwardingEnabled;
    m_filterSecureCore = false;
    m_filterTor = false;
    m_filterFavorites = false;
    updateChips();
    // Rebuilds through textChanged when there is a search to clear.
    if (m_searchEdit->text().isEmpty() == false)
    {
        m_searchEdit->clear();
        return;
    }
    rebuild();
}

void CountriesPage::onSettingsRead(const QMap<QString, QString>& settings)
{
    const bool forwarding = isOnString(settings.value(QStringLiteral("port-forwarding")).toLower().trimmed());
    const bool filterP2P = ServerFilters::p2pFilterAfterSettingsRead(m_portForwardingEnabled, forwarding, m_filterP2P);
    m_portForwardingEnabled = forwarding;
    if (filterP2P == m_filterP2P) return;

    m_filterP2P = filterP2P;
    updateChips();
    rebuild();
}

void CountriesPage::showDisablePortForwardingDialog(const QString& bodyText, const std::function<void()>& onConfirm)
{
    QDialog* dlg = new QDialog(this);
    dlg->setWindowTitle(tr("Disable Port Forwarding?"));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(true);

    QVBoxLayout* layout = new QVBoxLayout(dlg);
    layout->setSpacing(PF_DIALOG_SPACING);
    layout->setContentsMargins(PF_DIALOG_MARGIN, PF_DIALOG_MARGIN, PF_DIALOG_MARGIN, PF_DIALOG_BOTTOM_MARGIN);

    QLabel* msg = new QLabel(bodyText, dlg);
    msg->setWordWrap(true);
    msg->setTextFormat(Qt::RichText);
    layout->addWidget(msg);

    QHBoxLayout* btnRow = new QHBoxLayout();
    btnRow->setSpacing(PF_DIALOG_BUTTON_SPACING);
    QPushButton* goBackBtn = new QPushButton(tr("Go Back"), dlg);
    goBackBtn->setObjectName(QStringLiteral("secondaryButton"));
    QPushButton* disableBtn = new QPushButton(tr("Disable Port Forwarding"), dlg);
    disableBtn->setObjectName(QStringLiteral("primaryButton"));
    disableBtn->setDefault(true);
    // Both as tall as the primary button is on its own, and equally wide.
    const int btnH = disableBtn->sizeHint().height();
    goBackBtn->setFixedHeight(btnH);
    disableBtn->setFixedHeight(btnH);
    btnRow->addWidget(goBackBtn, 1);
    btnRow->addWidget(disableBtn, 1);
    layout->addLayout(btnRow);

    // Wide enough that "Disable Port Forwarding" is never cut short.
    const int needed = disableBtn->sizeHint().width() * PF_DIALOG_BUTTON_COUNT + btnRow->spacing()
                     + layout->contentsMargins().left() + layout->contentsMargins().right();
    dlg->setMinimumWidth(qMax(PF_DIALOG_MIN_WIDTH, needed));

    connect(goBackBtn, &QPushButton::clicked, dlg, &QDialog::reject);
    connect(disableBtn, &QPushButton::clicked, dlg, [this, dlg, onConfirm]()
    {
        m_manager->applyConfigValue(QStringLiteral("port-forwarding"), QStringLiteral("off"));
        onConfirm();
        dlg->accept();
    });
    dlg->exec();
}

// ============================================================
// Connecting
// ============================================================
bool CountriesPage::isLocal(const QString& code) const
{
    return m_localCountryCode.isEmpty() == false && code.compare(m_localCountryCode, Qt::CaseInsensitive) == 0;
}

bool CountriesPage::isLocked() const
{
    return m_isFreeUser == true && m_mode == Mode::Connect;
}

QString CountriesPage::lockedTooltip() const
{
    return tr("Country and city selection requires Proton VPN Plus.\n"
              "Free accounts are connected to a server chosen by Proton.\n"
              "Upgrade your plan to choose any country or city.");
}

void CountriesPage::updateAction()
{
    const QString text = m_mode == Mode::Choose ? tr("Choose") : tr("Connect");
    m_list->setAction(text, isLocked(), lockedTooltip());
    m_planNote->setVisible(isLocked());
}

void CountriesPage::requestLocation(const QString& countryCode, const QString& city)
{
    if (m_mode == Mode::Choose)
    {
        emit locationChosen(countryCode, city);
        return;
    }
    // Every way to ask for a location comes through here, so a Free account is stopped here.
    if (isLocked() == true) return;
    emit connectRequested(countryCode, city);
}
