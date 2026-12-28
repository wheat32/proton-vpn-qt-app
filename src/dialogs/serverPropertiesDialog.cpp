#include "serverPropertiesDialog.h"
#include "../connectionHistory.h"
#include "../debug.h"
#include "../favoritesManager.h"
#include "../geoUtils.h"
#include "../vpnManager.h"
#include "../cli/serverListCache.h"
#include "../cli/statusMonitor.h"
#include "../dialogs/measureDialog.h"
#include "../rating/latencyStats.h"
#include "../rating/ratingFormat.h"
#include "../rating/ratingStore.h"
#include "../rating/relativeTime.h"
#include "../widgets/sortArrowHeader.h"
#include "../widgets/svgLabel.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <optional>

namespace
{
constexpr int DIALOG_WIDTH        = 900;
// Room for the info card and several rows of servers; never taller than the screen.
constexpr int DIALOG_HEIGHT       = 760;
constexpr int DIALOG_MIN_WIDTH    = 560;
constexpr int DIALOG_MARGIN       = 20;
constexpr int DIALOG_SPACING      = 10;
constexpr int HEADER_SPACING      = 14;
constexpr int FLAG_W              = 48;
constexpr int FLAG_H              = 36;
constexpr int INFO_ROW_H_MARGIN   = 16;
constexpr int INFO_ROW_V_MARGIN   = 8;
constexpr int SECTION_TOP_SPACING = 6;
// Coordinates to two decimal places, as the server list gives them.
constexpr int COORDINATE_DECIMALS = 2;
// A cell of several addresses shows this many, and how many more there are.
constexpr int LIST_VALUES_SHOWN = 1;
// Room a column gives beyond its widest text: style.qss's padding (8 px each
// side of a cell, 8 and 22 around a header's text, the latter for the sort
// arrow) and some to spare.
constexpr int CELL_TEXT_ROOM   = 28;
constexpr int HEADER_TEXT_ROOM = 38;
// Above and below a header's text: style.qss's padding (6 px each side) and
// bottom border, and 6 px more each side. Set here, as each Qt style sizes a
// header its own way.
constexpr int HEADER_TEXT_V_ROOM = 25;
// Between the servers summary and the Measure buttons beside it.
constexpr int MEASURE_BUTTON_SPACING = 8;
// How often "measured ... ago" is brought up to date.
constexpr int AGE_REFRESH_MS = 1000;

// The table's columns, in order.
enum Column : int
{
    NameColumn,
    CityColumn,
    LoadColumn,
    LatencyColumn,
    DownloadColumn,
    PlanColumn,
    FeaturesColumn,
    StatusColumn,
    EntryIpColumn,
    ExitIpColumn,
    DomainColumn,
    COLUMN_COUNT,
};

QLabel* addSectionHeader(QWidget* parent, QVBoxLayout* layout, const QString& title)
{
    layout->addSpacing(SECTION_TOP_SPACING);
    QLabel* header = new QLabel(QLocale().toUpper(title), parent);
    header->setObjectName(QStringLiteral("appSectionHeader"));
    layout->addWidget(header);
    return header;
}

// A "name ... value" row in an info card; returns the value label.
QLabel* addInfoRow(QWidget* card, QVBoxLayout* cardLayout, const QString& name, const QString& value)
{
    if (cardLayout->count() > 0)
    {
        QFrame* divider = new QFrame(card);
        divider->setFrameShape(QFrame::HLine);
        divider->setObjectName(QStringLiteral("divider"));
        cardLayout->addWidget(divider);
    }
    QWidget* row = new QWidget(card);
    row->setObjectName(QStringLiteral("infoRow"));
    QHBoxLayout* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(INFO_ROW_H_MARGIN, INFO_ROW_V_MARGIN, INFO_ROW_H_MARGIN, INFO_ROW_V_MARGIN);
    QLabel* nameLabel = new QLabel(name, row);
    nameLabel->setObjectName(QStringLiteral("infoKey"));
    rowLayout->addWidget(nameLabel);
    rowLayout->addStretch();
    QLabel* valueLabel = new QLabel(value, row);
    valueLabel->setObjectName(QStringLiteral("infoValue"));
    valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rowLayout->addWidget(valueLabel);
    cardLayout->addWidget(row);
    return valueLabel;
}

// A latency or download speed cell. Sorts by the number in Qt::UserRole, a
// cell without one after any with one; on hover, says when it was measured.
class MeasuredItem : public QTableWidgetItem
{
public:
    // Nothing measured.
    MeasuredItem()
        : QTableWidgetItem(RatingFormat::none())
    {
        setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }

    MeasuredItem(const QString& text, const double value, const QDateTime& measuredAt)
        : QTableWidgetItem(text), m_measuredAt(measuredAt)
    {
        setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        setData(Qt::UserRole, value);
    }

    // The tooltip is worked out on hover, so "5 minutes ago" is never stale.
    QVariant data(const int role) const override
    {
        const QVariant base = QTableWidgetItem::data(role);
        if (role != Qt::ToolTipRole || m_measuredAt.isValid() == false)
        {
            return base;
        }
        const QString measured = QCoreApplication::translate("ServerPropertiesDialog", "Measured %1 (%2)")
                                     .arg(RelativeTime::describe(m_measuredAt, QDateTime::currentDateTimeUtc()),
                                          RelativeTime::exact(m_measuredAt));
        // After the connected server's note, when there is one.
        const QString other = base.toString();
        return other.isEmpty() == true ? measured : other + QLatin1Char('\n') + measured;
    }

    bool operator<(const QTableWidgetItem& other) const override
    {
        const QVariant mine = data(Qt::UserRole);
        const QVariant theirs = other.data(Qt::UserRole);
        if (mine.isValid() != theirs.isValid())
        {
            return mine.isValid();
        }
        return mine.isValid() == true && mine.toDouble() < theirs.toDouble();
    }

private:
    QDateTime m_measuredAt;
};

// A server's latency: the median of its entry addresses', measured when the
// newest of them was.
QTableWidgetItem* latencyItem(const ServerList::Server& server, const QHash<QString, int>& latencies)
{
    const std::optional<int> ms = LatencyStats::serverLatency(server, latencies);
    if (ms.has_value() == false)
    {
        return new MeasuredItem();
    }
    QDateTime newest;
    for (const QString& address : server.entryIps)
    {
        const std::optional<RatingStore::Reading> reading = RatingStore::instance().latencyOfAddress(address);
        if (reading.has_value() == true && (newest.isValid() == false || reading->measuredAt > newest))
        {
            newest = reading->measuredAt;
        }
    }
    return new MeasuredItem(RatingFormat::latency(*ms), *ms, newest);
}

// The download speed a test through this server got.
QTableWidgetItem* downloadItem(const QString& server)
{
    const std::optional<RatingStore::Reading> reading = RatingStore::instance().downloadOfServer(server);
    if (reading.has_value() == false)
    {
        return new MeasuredItem();
    }
    return new MeasuredItem(RatingFormat::download(reading->value), reading->value, reading->measuredAt);
}

// "40.79° N, 74.06° W"
QString coordinatesText(const double latitude, const double longitude)
{
    const QLocale locale;
    return QCoreApplication::translate("ServerPropertiesDialog", "%1° %2, %3° %4")
        .arg(locale.toString(std::abs(latitude), 'f', COORDINATE_DECIMALS),
             latitude >= 0.0 ? QCoreApplication::translate("ServerPropertiesDialog", "N")
                             : QCoreApplication::translate("ServerPropertiesDialog", "S"),
             locale.toString(std::abs(longitude), 'f', COORDINATE_DECIMALS),
             longitude >= 0.0 ? QCoreApplication::translate("ServerPropertiesDialog", "E")
                              : QCoreApplication::translate("ServerPropertiesDialog", "W"));
}

// The table header's font: style.qss makes its text bold.
QFont headerFont(const QTableWidget* table)
{
    QFont font = table->horizontalHeader()->font();
    font.setBold(true);
    return font;
}

QTableWidgetItem* makeItem(const QString& text)
{
    QTableWidgetItem* item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}

// The first of a server's addresses and how many more there are; all of them
// on hover. Secure Core servers can have a dozen, which would swamp the table.
QTableWidgetItem* makeListItem(const QStringList& values)
{
    QString text = values.mid(0, LIST_VALUES_SHOWN).join(QStringLiteral(", "));
    if (values.size() > LIST_VALUES_SHOWN)
    {
        text += QCoreApplication::translate("ServerPropertiesDialog", " (+%1)").arg(values.size() - LIST_VALUES_SHOWN);
    }
    QTableWidgetItem* item = makeItem(text);
    if (values.size() > LIST_VALUES_SHOWN)
    {
        item->setToolTip(values.join(QLatin1Char('\n')));
    }
    return item;
}
} // namespace

ServerPropertiesDialog::ServerPropertiesDialog(VpnManager* manager, const QString& countryCode,
                                               const QString& countryName, const QString& city,
                                               QWidget* parent)
    : QDialog(parent), m_manager(manager), m_countryCode(countryCode.toUpper()),
      m_countryName(GeoUtils::countryName(countryCode, countryName)), m_city(city)
{
    const QString place = m_city.isEmpty() == true
        ? m_countryName
        : GeoUtils::cityWithRegion(m_countryCode, m_city);
    setWindowTitle(tr("%1 Properties").arg(place));
    setModal(true);
    setMinimumWidth(DIALOG_MIN_WIDTH);
    resize(DIALOG_WIDTH, std::min(DIALOG_HEIGHT, screen()->availableGeometry().height()));

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_MARGIN);
    layout->setSpacing(DIALOG_SPACING);

    //  Header: flag, place, and what it is
    {
        QHBoxLayout* header = new QHBoxLayout();
        header->setSpacing(HEADER_SPACING);
        SvgLabel* flag = new SvgLabel(QStringLiteral(":/flags/") + m_countryCode.toLower(), {FLAG_W, FLAG_H},
                                      QColor(), this);
        header->addWidget(flag, 0, Qt::AlignVCenter);

        QVBoxLayout* titles = new QVBoxLayout();
        titles->setSpacing(0);
        QLabel* title = new QLabel(place, this);
        title->setObjectName(QStringLiteral("sectionTitle"));
        titles->addWidget(title);
        QLabel* subtitle = new QLabel(m_city.isEmpty() == true
                                          ? tr("Connects to the fastest server in the country")
                                          : m_countryName,
                                      this);
        subtitle->setObjectName(QStringLiteral("infoKey"));
        titles->addWidget(subtitle);
        header->addLayout(titles, 1);
        layout->addLayout(header);
    }

    //  Location
    addSectionHeader(this, layout, tr("Location"));
    QWidget* card = new QWidget(this);
    card->setObjectName(QStringLiteral("infoCard"));
    QVBoxLayout* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);
    layout->addWidget(card);

    addInfoRow(card, cardLayout, tr("Country"), QStringLiteral("%1 (%2)").arg(m_countryName, m_countryCode));
    addInfoRow(card, cardLayout, tr("City"), m_city.isEmpty() == true
                                                 ? tr("Any: the fastest server")
                                                 : GeoUtils::cityWithRegion(m_countryCode, m_city));
    m_featuresValue = addInfoRow(card, cardLayout, tr("Features"), tr("Loading…"));
    if (m_city.isEmpty() == false)
    {
        m_coordinatesValue = addInfoRow(card, cardLayout, tr("Coordinates"), tr("Loading…"));
    }
    addInfoRow(card, cardLayout, tr("Favorite"),
               FavoritesManager::instance().isFavorite(m_countryCode, m_city) == true ? tr("Yes") : tr("No"));

    // The history keeps only the most recent connections.
    QString lastConnected = tr("Not in your recent connections");
    for (const ConnectionEntry& entry : ConnectionHistory::instance().entries())
    {
        if (entry.countryCode.compare(m_countryCode, Qt::CaseInsensitive) == 0
            && entry.city.compare(m_city, Qt::CaseInsensitive) == 0)
        {
            lastConnected = QLocale().toString(entry.connectedAt, QLocale::LongFormat);
            break;
        }
    }
    addInfoRow(card, cardLayout, tr("Last Connected"), lastConnected);

    m_connectionValue = addInfoRow(card, cardLayout, tr("Connection"), QString());
    showConnection();
    m_latencyMeasured = addInfoRow(card, cardLayout, tr("Latency Measured"), QString());
    m_downloadMeasured = addInfoRow(card, cardLayout, tr("Download Speed Measured"), QString());
    showMeasuredTimes();
    QTimer* ageTimer = new QTimer(this);
    connect(ageTimer, &QTimer::timeout, this, &ServerPropertiesDialog::showMeasuredTimes);
    ageTimer->start(AGE_REFRESH_MS);

    //  Servers
    addSectionHeader(this, layout, tr("Servers"));
    QHBoxLayout* summaryRow = new QHBoxLayout();
    summaryRow->setSpacing(MEASURE_BUTTON_SPACING);
    m_serversSummary = new QLabel(tr("Loading the server list…"), this);
    m_serversSummary->setObjectName(QStringLiteral("infoKey"));
    m_serversSummary->setWordWrap(true);
    summaryRow->addWidget(m_serversSummary, 1);
    // Their results go in the table's Latency and Download columns.
    QPushButton* latencyButton = new QPushButton(tr("Measure Latency"), this);
    QPushButton* downloadButton = new QPushButton(tr("Measure Download Speed"), this);
    for (QPushButton* button : {latencyButton, downloadButton})
    {
        button->setObjectName(QStringLiteral("secondaryButton"));
        button->setCursor(Qt::PointingHandCursor);
        button->setAutoDefault(false);
        summaryRow->addWidget(button, 0, Qt::AlignVCenter);
    }
    layout->addLayout(summaryRow);
    connect(latencyButton, &QPushButton::clicked, this, [this]()
    {
        MeasureDialog::run(m_manager, ServerRater::Kind::Latency, m_countryCode, m_city, this);
    });
    connect(downloadButton, &QPushButton::clicked, this, [this]()
    {
        MeasureDialog::run(m_manager, ServerRater::Kind::Download, m_countryCode, m_city, this);
    });
    // It connects to the location, which the CLI turns down on the free plan.
    if (m_manager->accountType() == AccountType::Free)
    {
        downloadButton->setEnabled(false);
        downloadButton->setToolTip(tr("Choosing where to connect needs a paid plan."));
    }

    m_table = new QTableWidget(0, COLUMN_COUNT, this);
    m_table->setObjectName(QStringLiteral("serverTable"));
    m_table->setHorizontalHeader(new SortArrowHeader(m_table));
    m_table->horizontalHeader()->setFixedHeight(QFontMetrics(headerFont(m_table)).height() + HEADER_TEXT_V_ROOM);
    m_table->setHorizontalHeaderLabels({tr("Server"), tr("City"), tr("Load %"), tr("Latency"), tr("Download"),
                                        tr("Plan"), tr("Features"), tr("Status"), tr("Entry IP"), tr("Exit IP"),
                                        tr("Domain")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->setHighlightSections(false);
    // Every server here is in the one city.
    m_table->setColumnHidden(CityColumn, m_city.isEmpty() == false);
    m_table->setVisible(false);
    layout->addWidget(m_table, 1);
    // New results fill in the Latency and Download columns.
    connect(&RatingStore::instance(), &RatingStore::changed, this, [this]()
    {
        showMeasuredTimes();
        if (ServerListCache::instance().hasServers() == true)
        {
            showServers(true);
        }
    });

    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // The connection changes under the window: a measurement opens it as its
    // connection comes back, before the server it went to is known.
    const auto followConnection = [this]()
    {
        showConnection();
        // The connected server's row is in bold.
        if (ServerListCache::instance().hasServers() == true)
        {
            showServers(true);
        }
    };
    connect(m_manager, &VpnManager::connectionStateChanged, this, followConnection);
    connect(m_manager, &VpnManager::connectedServerLearned, this, followConnection);
    // Shown at once from the last read, then again when this one finishes:
    // the CLI updates loads every few minutes.
    ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == true)
    {
        showServers(true);
    }
    connect(&cache, &ServerListCache::loaded, this, [this](const bool ok)
    {
        showServers(ok);
        logServers();
    });
    cache.reload();
}

void ServerPropertiesDialog::logServers() const
{
    if (VerboseLog::isOn() == false) return;
    const QString where = m_city.isEmpty() == true ? m_countryName : m_city + QStringLiteral(", ") + m_countryName;
    const ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == false)
    {
        DBG_VERBOSE(QStringLiteral("Properties of %1: no servers, as the CLI's server list could not be read.")
                        .arg(where));
        return;
    }

    // In the table's order.
    QList<ServerList::Server> servers = ServerList::serversAt(cache.servers(), m_countryCode, m_city);
    std::sort(servers.begin(), servers.end(),
              [](const ServerList::Server& a, const ServerList::Server& b) { return a.name < b.name; });
    qsizetype nodeCount = 0;
    for (const ServerList::Server& server : servers)
    {
        nodeCount += server.nodes.size();
    }
    DBG_VERBOSE(QStringLiteral("Properties of %1 (%2): %3 servers, %4 nodes.")
                    .arg(where, m_countryCode).arg(servers.size()).arg(nodeCount));
    for (const ServerList::Server& server : servers)
    {
        DBG_VERBOSE(QStringLiteral("  ") + ServerList::describe(server));
        for (const ServerList::Node& node : server.nodes)
        {
            DBG_VERBOSE(QStringLiteral("    ") + ServerList::describe(node));
        }
    }
}

void ServerPropertiesDialog::sizeColumns() const
{
    // From the text alone, not resizeColumnsToContents(): each Qt style pads
    // cells its own way, and the columns should come out the same in all.
    const QFontMetrics headerMetrics(headerFont(m_table));
    // Bold, as the connected server's row is.
    QFont itemFont = m_table->font();
    itemFont.setBold(true);
    const QFontMetrics itemMetrics(itemFont);
    for (int column = 0; column < COLUMN_COUNT; ++column)
    {
        int width = headerMetrics.horizontalAdvance(m_table->horizontalHeaderItem(column)->text()) + HEADER_TEXT_ROOM;
        for (int row = 0; row < m_table->rowCount(); ++row)
        {
            const QTableWidgetItem* item = m_table->item(row, column);
            if (item != nullptr)
            {
                width = std::max(width, itemMetrics.horizontalAdvance(item->text()) + CELL_TEXT_ROOM);
            }
        }
        m_table->setColumnWidth(column, width);
    }
}

QString ServerPropertiesDialog::connectedServerHere() const
{
    const QString status = m_manager->connectedServer();
    const bool here = m_manager->currentState() == VpnState::Connected
        && StatusMonitor::parseCountryFromServer(status).compare(m_countryCode, Qt::CaseInsensitive) == 0
        && (m_city.isEmpty() == true
            || StatusMonitor::parseCityFromServer(status).compare(m_city, Qt::CaseInsensitive) == 0);
    return here == true ? StatusMonitor::parseServerName(status) : QString();
}

void ServerPropertiesDialog::showConnection() const
{
    const QString connectedServer = connectedServerHere();
    m_connectionValue->setText(connectedServer.isEmpty() == true ? tr("Not connected here")
                                                                 : tr("Connected to %1").arg(connectedServer));
}

void ServerPropertiesDialog::showMeasuredTimes() const
{
    const RatingStore& store = RatingStore::instance();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto show = [&now](QLabel* label, const std::optional<RatingStore::Reading>& reading)
    {
        if (reading.has_value() == false)
        {
            label->setText(tr("Not measured"));
            label->setToolTip(QString());
            return;
        }
        label->setText(RelativeTime::describe(reading->measuredAt, now));
        label->setToolTip(RelativeTime::exact(reading->measuredAt));
    };
    show(m_latencyMeasured, store.latencyAt(m_countryCode, m_city));
    show(m_downloadMeasured, store.downloadAt(m_countryCode, m_city));
}

void ServerPropertiesDialog::showServers(const bool ok)
{
    const ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == false)
    {
        if (ok == false)
        {
            m_serversSummary->setText(tr("The server details are not available: the Proton VPN CLI's "
                                         "server list could not be read."));
            m_featuresValue->setText(tr("Unknown"));
            if (m_coordinatesValue != nullptr)
            {
                m_coordinatesValue->setText(tr("Unknown"));
            }
            // The CLI still names a city's features.
            if (m_city.isEmpty() == false)
            {
                QPointer<QLabel> featuresValue = m_featuresValue;
                m_manager->fetchCityFeatures(m_countryCode, m_city, [featuresValue](const QString& features)
                {
                    if (featuresValue != nullptr && features.isEmpty() == false)
                    {
                        featuresValue->setText(features);
                    }
                });
            }
        }
        return;
    }

    const QList<ServerList::Server> servers = ServerList::serversAt(cache.servers(), m_countryCode, m_city);
    const ServerList::Summary summary = ServerList::summarize(servers);

    int features = 0;
    for (const ServerList::Server& server : servers)
    {
        features |= server.features;
    }
    const QStringList featureNames = ServerList::featureNames(features);
    m_featuresValue->setText(featureNames.isEmpty() == true ? tr("None") : featureNames.join(QStringLiteral(", ")));
    if (m_coordinatesValue != nullptr)
    {
        m_coordinatesValue->setText(servers.isEmpty() == true
                                        ? tr("Unknown")
                                        : coordinatesText(servers.first().latitude, servers.first().longitude));
    }

    if (servers.isEmpty() == true)
    {
        m_serversSummary->setText(tr("The Proton VPN CLI's server list has no servers here."));
        m_table->setVisible(false);
        return;
    }
    QString text = summary.count == 1
        ? tr("1 server, %1 online, %2 for free accounts.").arg(summary.online).arg(summary.free)
        : tr("%1 servers, %2 online, %3 for free accounts.").arg(summary.count).arg(summary.online).arg(summary.free);
    if (summary.online > 0)
    {
        text += QLatin1Char(' ') + tr("Load %1% to %2%, %3% on average.")
                                       .arg(summary.minLoad).arg(summary.maxLoad).arg(summary.averageLoad);
    }
    m_serversSummary->setText(text);

    // Rebuilt in full: a reload replaces every row.
    const QString connected = connectedServerHere();
    const QHash<QString, int> latencies = RatingStore::instance().addressLatencies();
    m_table->setSortingEnabled(false);
    m_table->setRowCount(static_cast<int>(servers.size()));
    for (int row = 0; row < servers.size(); ++row)
    {
        const ServerList::Server& server = servers.at(row);
        QTableWidgetItem* load = makeItem(QString());
        // A number, so the column sorts by it.
        load->setData(Qt::DisplayRole, server.load);
        const QList<QTableWidgetItem*> items = {
            makeItem(server.name),
            makeItem(server.city),
            load,
            latencyItem(server, latencies),
            downloadItem(server.name),
            makeItem(ServerList::tierName(server.tier)),
            makeItem(ServerList::featureNames(server.features).join(QStringLiteral(", "))),
            makeItem(server.online == true ? tr("Online") : tr("Offline")),
            makeListItem(server.entryIps),
            makeListItem(server.exitIps),
            makeListItem(server.domains),
        };
        for (int column = 0; column < COLUMN_COUNT; ++column)
        {
            QTableWidgetItem* item = items.at(column);
            if (server.name == connected)
            {
                QFont font = item->font();
                font.setBold(true);
                item->setFont(font);
                item->setToolTip(tr("Connected to this server"));
            }
            m_table->setItem(row, column, item);
        }
    }
    m_table->setSortingEnabled(true);
    m_table->sortByColumn(NameColumn, Qt::AscendingOrder);
    sizeColumns();
    m_table->setVisible(true);
}
