#include "accountPage.h"

#include <algorithm>

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "../debug.h"
#include "../geoUtils.h"
#include "../uiHelpers.h"
#include "../cli/flatpakUtils.h"
#include "../rating/ratingFormat.h"
#include "../widgets/elidaLabel.h"
#include "../widgets/styleUtils.h"

namespace
{
// The page, and the column its cards stand in, which stays readable on a wide window.
constexpr int PAGE_MARGIN        = 16;
constexpr int CONTENT_MAX_WIDTH  = 680;
constexpr int SECTION_SPACING    = 8;
constexpr int SECTION_GAP        = 14;
constexpr int HEADER_BUTTON_SIZE = 30;
constexpr int SPINNER_INTERVAL_MS = 200;

// Inside the cards.
constexpr int CARD_PADDING       = 18;
constexpr int CARD_SPACING       = 14;
constexpr int NAME_SPACING       = 6;
constexpr int FEATURE_SPACING    = 10;
constexpr int FEATURE_ICON       = 16;
constexpr int FEATURE_ICON_GAP   = 12;
constexpr int LINK_ICON          = 12;
constexpr int LINK_ICON_GAP      = 6;
// The least room a card's text keeps beside its button; with less, the button goes under it.
constexpr int TEXT_BESIDE_BUTTON = 260;

// The avatar: a circle with the account name's first letter.
constexpr int    AVATAR_SIZE       = 56;
constexpr int    AVATAR_LETTER_PX  = 24;
constexpr qreal  GRADIENT_START    = 0.0;
constexpr qreal  GRADIENT_END      = 1.0;
constexpr QColor AVATAR_TOP(0x8a, 0x6d, 0xff);
constexpr QColor AVATAR_BOTTOM(0x5a, 0x3d, 0xe0);
constexpr QColor AVATAR_LETTER(0xff, 0xff, 0xff);
constexpr QColor ACCENT(0x6d, 0x4a, 0xff);
// What the CLI turns down on the free plan: muted, readable on either theme's cards.
constexpr QColor LOCKED(0x88, 0x88, 0xaa);

const QString MANAGE_URL  = QStringLiteral("https://account.protonvpn.com");
const QString UPGRADE_URL = QStringLiteral("https://account.protonvpn.com/pricing");

// QDesktopServices::openUrl() can silently do nothing on some Wayland
// desktops, so the browser is started directly (as the update dialog does).
void openInBrowser(const QString& url, QWidget* parent)
{
    const auto [program, args] = buildHostCommand(QStringLiteral("xdg-open"), {url});
    if (QProcess::startDetached(program, args) == true) return;
    DBG_APP(QStringLiteral("Failed to open the browser for ") + url);
    QMessageBox::information(parent, QCoreApplication::translate("AccountPage", "Open Manually"),
                             QCoreApplication::translate("AccountPage",
                                                         "Your browser could not be opened. Visit this page:\n\n%1")
                                 .arg(url));
}

QPixmap featureIcon(const AccountType type)
{
    const QString resource = type == AccountType::Free ? QStringLiteral(":/assets/lock-fill.svg")
                                                       : QStringLiteral(":/assets/check-white.svg");
    return GeoUtils::svgPixmap(resource, FEATURE_ICON, FEATURE_ICON, type == AccountType::Free ? LOCKED : ACCENT);
}

// The "opens in your browser" arrow, with room after it: a button draws its
// icon hard against its text.
QIcon linkIcon()
{
    const QPixmap arrow = GeoUtils::svgPixmap(QStringLiteral(":/assets/box-arrow-up-right.svg"), LINK_ICON, LINK_ICON,
                                              ACCENT);
    const qreal ratio = arrow.devicePixelRatio();
    QPixmap padded(QSize(LINK_ICON + LINK_ICON_GAP, LINK_ICON) * ratio);
    padded.setDevicePixelRatio(ratio);
    padded.fill(Qt::transparent);
    QPainter painter(&padded);
    painter.drawPixmap(0, 0, arrow);
    painter.end();
    return QIcon(padded);
}

// A card's button beside its text, or under it when there is not room.
void placeButton(QBoxLayout* row, QWidget* button, const bool beside)
{
    const QBoxLayout::Direction direction = beside == true ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (row->direction() == direction) return;
    row->setDirection(direction);
    row->setAlignment(button, beside == true ? Qt::AlignVCenter : Qt::AlignLeft);
}

QWidget* makeCard(QWidget* parent, QBoxLayout* into)
{
    QWidget* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("infoCard"));
    into->addWidget(card);
    return card;
}

QLabel* makeHeader(const QString& text, QWidget* parent, QBoxLayout* into)
{
    QLabel* header = new QLabel(text.toUpper(), parent);
    header->setObjectName(QStringLiteral("appSectionHeader"));
    into->addWidget(header);
    return header;
}
} // namespace

// ============================================================
// AccountAvatar
// ============================================================
class AccountAvatar : public QWidget
{
public:
    explicit AccountAvatar(QWidget* parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("accountAvatar"));
        setFixedSize(AVATAR_SIZE, AVATAR_SIZE);
    }

    // The account name's first letter; none while it is not known.
    void setName(const QString& name)
    {
        m_letter = name.trimmed().left(1).toUpper();
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QLinearGradient gradient(rect().topLeft(), rect().bottomRight());
        gradient.setColorAt(GRADIENT_START, AVATAR_TOP);
        gradient.setColorAt(GRADIENT_END, AVATAR_BOTTOM);
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(rect());
        if (m_letter.isEmpty() == true) return;
        QFont letterFont = font();
        letterFont.setPixelSize(AVATAR_LETTER_PX);
        letterFont.setWeight(QFont::Bold);
        painter.setFont(letterFont);
        painter.setPen(AVATAR_LETTER);
        painter.drawText(rect(), Qt::AlignCenter, m_letter);
    }

private:
    QString m_letter;
};

// ============================================================
// AccountPage
// ============================================================
AccountPage::AccountPage(VpnManager* manager, QWidget* parent)
    : QWidget(parent), m_manager(manager)
{
    QVBoxLayout* pageLayout = new QVBoxLayout(this);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);
    pageLayout->addWidget(m_scroll);

    QWidget* surface = new QWidget(m_scroll);
    QHBoxLayout* surfaceLayout = new QHBoxLayout(surface);
    surfaceLayout->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN);
    QWidget* column = new QWidget(surface);
    column->setMaximumWidth(CONTENT_MAX_WIDTH);
    surfaceLayout->addWidget(column);
    m_scroll->setWidget(surface);

    QVBoxLayout* layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(SECTION_SPACING);

    //  Title
    QHBoxLayout* header = new QHBoxLayout();
    QLabel* title = new QLabel(tr("Account"), column);
    title->setObjectName(QStringLiteral("sectionTitle"));
    header->addWidget(title, 1);
    m_refreshBtn = new QToolButton(column);
    m_refreshBtn->setObjectName(QStringLiteral("refreshButton"));
    m_refreshBtn->setText(QStringLiteral("↻"));
    m_refreshBtn->setToolTip(tr("Refresh"));
    m_refreshBtn->setFixedSize(HEADER_BUTTON_SIZE, HEADER_BUTTON_SIZE);
    m_refreshBtn->setCursor(Qt::PointingHandCursor);
    connect(m_refreshBtn, &QToolButton::clicked, this, &AccountPage::refresh);
    header->addWidget(m_refreshBtn);
    layout->addLayout(header);
    layout->addSpacing(SECTION_GAP);

    //  Who is signed in
    QWidget* profile = makeCard(column, layout);
    m_profileRow = new QBoxLayout(QBoxLayout::LeftToRight, profile);
    m_profileRow->setContentsMargins(CARD_PADDING, CARD_PADDING, CARD_PADDING, CARD_PADDING);
    m_profileRow->setSpacing(CARD_SPACING);
    QHBoxLayout* identity = new QHBoxLayout();
    identity->setSpacing(CARD_SPACING);
    m_avatar = new AccountAvatar(profile);
    identity->addWidget(m_avatar, 0, Qt::AlignVCenter);
    QVBoxLayout* nameColumn = new QVBoxLayout();
    nameColumn->setSpacing(NAME_SPACING);
    nameColumn->addStretch();
    // The name, then its plan right after it: the name is no wider than its
    // text (see showName()), and gives way to the badge when space runs out.
    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setSpacing(NAME_SPACING);
    m_nameLabel = new ElideLabel(QString(), profile);
    m_nameLabel->setObjectName(QStringLiteral("accountName"));
    nameRow->addWidget(m_nameLabel, 1);
    m_planBadge = new QLabel(profile);
    m_planBadge->setObjectName(QStringLiteral("planBadge"));
    m_planBadge->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_planBadge->hide();
    nameRow->addWidget(m_planBadge, 0, Qt::AlignVCenter);
    nameRow->addStretch();
    nameColumn->addLayout(nameRow);
    QLabel* through = new QLabel(tr("Signed in through the Proton VPN CLI"), profile);
    through->setObjectName(QStringLiteral("settingsDesc"));
    through->setWordWrap(true);
    nameColumn->addWidget(through);
    nameColumn->addStretch();
    identity->addLayout(nameColumn, 1);
    m_profileRow->addLayout(identity, 1);
    m_manageBtn = new QPushButton(tr("Manage Account"), profile);
    m_manageBtn->setObjectName(QStringLiteral("secondaryButton"));
    m_manageBtn->setIcon(linkIcon());
    m_manageBtn->setIconSize(QSize(LINK_ICON + LINK_ICON_GAP, LINK_ICON));
    m_manageBtn->setCursor(Qt::PointingHandCursor);
    m_manageBtn->setToolTip(tr("Open Proton's account website in your browser"));
    connect(m_manageBtn, &QPushButton::clicked, this, [this]()
    {
        openInBrowser(MANAGE_URL, window());
    });
    m_profileRow->addWidget(m_manageBtn, 0, Qt::AlignVCenter);
    showName(RatingFormat::none());
    layout->addSpacing(SECTION_GAP);

    //  What the CLI lets this app do
    makeHeader(tr("What the CLI Allows"), column, layout);
    QWidget* plan = makeCard(column, layout);
    QVBoxLayout* planLayout = new QVBoxLayout(plan);
    planLayout->setContentsMargins(CARD_PADDING, CARD_PADDING, CARD_PADDING, CARD_PADDING);
    planLayout->setSpacing(CARD_SPACING);
    QVBoxLayout* planHeading = new QVBoxLayout();
    planHeading->setSpacing(NAME_SPACING);
    m_planTitle = new QLabel(plan);
    m_planTitle->setObjectName(QStringLiteral("planTitle"));
    planHeading->addWidget(m_planTitle);
    m_planText = new QLabel(plan);
    m_planText->setObjectName(QStringLiteral("settingsDesc"));
    m_planText->setWordWrap(true);
    planHeading->addWidget(m_planText);
    planLayout->addLayout(planHeading);

    // What the app cannot do for a free account, because the CLI will not.
    m_featureList = new QWidget(plan);
    m_featureList->setObjectName(QStringLiteral("featureList"));
    QVBoxLayout* featureLayout = new QVBoxLayout(m_featureList);
    featureLayout->setContentsMargins(0, 0, 0, 0);
    featureLayout->setSpacing(FEATURE_SPACING);
    const QStringList features = {
        tr("Connecting to a country, city or server you choose"),
        tr("Secure Core, P2P and Tor servers"),
        tr("The NetShield, VPN Accelerator, NAT type, port forwarding and custom DNS settings"),
        tr("Download speed measurements, which connect to each location"),
        tr("Recent connections and favorites, which connect to a location you chose"),
    };
    for (const QString& feature : features)
    {
        QHBoxLayout* row = new QHBoxLayout();
        row->setSpacing(FEATURE_ICON_GAP);
        QLabel* text = new QLabel(feature, m_featureList);
        text->setObjectName(QStringLiteral("featureText"));
        text->setWordWrap(true);
        // As tall as the text's first line, so the icon is centered on it.
        QLabel* icon = new QLabel(m_featureList);
        icon->setFixedSize(FEATURE_ICON, text->fontMetrics().height());
        icon->setAlignment(Qt::AlignCenter);
        row->addWidget(icon, 0, Qt::AlignTop);
        m_featureIcons.append(icon);
        row->addWidget(text, 1);
        featureLayout->addLayout(row);
    }
    planLayout->addWidget(m_featureList);

    // Who decides the plans, and where they are.
    m_planFooter = new QWidget(plan);
    m_planFooter->setObjectName(QStringLiteral("featureList"));
    m_footerRow = new QBoxLayout(QBoxLayout::LeftToRight, m_planFooter);
    m_footerRow->setContentsMargins(0, 0, 0, 0);
    m_footerRow->setSpacing(CARD_SPACING);
    QLabel* footerText = new QLabel(tr("Proton decides what each plan includes; this app only follows the CLI."),
                                    m_planFooter);
    footerText->setObjectName(QStringLiteral("settingsDesc"));
    footerText->setWordWrap(true);
    m_footerRow->addWidget(footerText, 1);
    m_plansBtn = new QPushButton(tr("Proton's Plans"), m_planFooter);
    m_plansBtn->setObjectName(QStringLiteral("secondaryButton"));
    m_plansBtn->setIcon(linkIcon());
    m_plansBtn->setIconSize(QSize(LINK_ICON + LINK_ICON_GAP, LINK_ICON));
    m_plansBtn->setCursor(Qt::PointingHandCursor);
    m_plansBtn->setToolTip(tr("Open Proton's pricing page in your browser"));
    connect(m_plansBtn, &QPushButton::clicked, this, [this]()
    {
        openInBrowser(UPGRADE_URL, window());
    });
    m_footerRow->addWidget(m_plansBtn, 0, Qt::AlignVCenter);
    planLayout->addWidget(m_planFooter);
    layout->addSpacing(SECTION_GAP);

    //  Signing out
    makeHeader(tr("Session"), column, layout);
    QWidget* session = makeCard(column, layout);
    m_sessionRow = new QBoxLayout(QBoxLayout::LeftToRight, session);
    m_sessionRow->setContentsMargins(CARD_PADDING, CARD_PADDING, CARD_PADDING, CARD_PADDING);
    m_sessionRow->setSpacing(CARD_SPACING);
    QVBoxLayout* sessionText = new QVBoxLayout();
    sessionText->setSpacing(NAME_SPACING);
    QLabel* signOutTitle = new QLabel(tr("Sign Out"), session);
    signOutTitle->setObjectName(QStringLiteral("infoKey"));
    sessionText->addWidget(signOutTitle);
    QLabel* signOutText = new QLabel(tr("Signs the Proton VPN CLI out of your account on this computer, and "
                                        "disconnects the VPN if it is connected."),
                                     session);
    signOutText->setObjectName(QStringLiteral("settingsDesc"));
    signOutText->setWordWrap(true);
    sessionText->addWidget(signOutText);
    m_sessionRow->addLayout(sessionText, 1);
    m_signOutBtn = new QPushButton(tr("Sign Out"), session);
    m_signOutBtn->setObjectName(QStringLiteral("dangerButton"));
    m_signOutBtn->setCursor(Qt::PointingHandCursor);
    connect(m_signOutBtn, &QPushButton::clicked, this, &AccountPage::signOutRequested);
    m_sessionRow->addWidget(m_signOutBtn, 0, Qt::AlignVCenter);

    layout->addStretch();

    m_spinnerTimer = new QTimer(this);
    m_spinnerTimer->setInterval(SPINNER_INTERVAL_MS);
    connect(m_spinnerTimer, &QTimer::timeout, this, [this]()
    {
        m_spinnerFrame = (m_spinnerFrame + 1) % kSpinnerFrameCount;
        showName(tr("%1 Loading…").arg(QString::fromUtf8(kSpinnerFrames[m_spinnerFrame])));
    });

    connect(m_manager, &VpnManager::infoReady, this, &AccountPage::onInfoReady);
    connect(m_manager, &VpnManager::accountTypeReady, this, &AccountPage::onAccountTypeReady);
    // The plan already known (fetched at startup or sign-in).
    onAccountTypeReady(m_manager->accountType());
}

void AccountPage::refresh()
{
    showLoading();
    m_manager->fetchInfo();
    m_manager->fetchSettings(); // also reports the plan
}

void AccountPage::showLoading()
{
    m_refreshBtn->setEnabled(false);
    m_spinnerFrame = 0;
    showName(tr("%1 Loading…").arg(QString::fromUtf8(kSpinnerFrames[0])));
    m_spinnerTimer->start();
}

void AccountPage::showName(const QString& text)
{
    m_nameLabel->setText(text);
    m_nameLabel->setMaximumWidth(m_nameLabel->fullTextWidth());
}

bool AccountPage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_scroll->viewport() && event->type() == QEvent::Resize)
    {
        fitButtons();
    }
    return QWidget::eventFilter(watched, event);
}

void AccountPage::fitButtons()
{
    const int column = std::min(CONTENT_MAX_WIDTH, m_scroll->viewport()->width() - 2 * PAGE_MARGIN);
    const int inside = column - 2 * CARD_PADDING;
    // The profile also keeps room for the whole name and its plan, so a
    // narrowing window moves the button before it shortens the name.
    const int nameRow = m_nameLabel->fullTextWidth() + NAME_SPACING + m_planBadge->sizeHint().width();
    const int profileText = AVATAR_SIZE + CARD_SPACING + std::max(TEXT_BESIDE_BUTTON, nameRow);
    placeButton(m_profileRow, m_manageBtn, profileText + CARD_SPACING + m_manageBtn->sizeHint().width() <= inside);
    placeButton(m_footerRow, m_plansBtn, TEXT_BESIDE_BUTTON + CARD_SPACING + m_plansBtn->sizeHint().width() <= inside);
    placeButton(m_sessionRow, m_signOutBtn,
                TEXT_BESIDE_BUTTON + CARD_SPACING + m_signOutBtn->sizeHint().width() <= inside);
}

void AccountPage::onInfoReady(const QMap<QString, QString>& info)
{
    m_spinnerTimer->stop();
    m_refreshBtn->setEnabled(true);
    QString name = info.value(QStringLiteral("Account")).trimmed();
    if (name == QStringLiteral("None"))
    {
        name.clear();
    }
    m_avatar->setName(name);
    showName(name.isEmpty() == true ? RatingFormat::none() : name);
    fitButtons();
}

void AccountPage::onAccountTypeReady(const AccountType type)
{
    switch (type)
    {
        case AccountType::Free:
            m_planBadge->setText(tr("Free"));
            setStyleProperty(m_planBadge, "plan", QStringLiteral("free"));
            m_planTitle->setText(tr("Free plan"));
            m_planText->setText(tr("This app is an unofficial front-end for the Proton VPN CLI, so it can only do what "
                                   "the CLI allows your account. On the free plan, the CLI connects you to a server it "
                                   "chooses, and turns down the rest, so these are unavailable here:"));
            break;

        case AccountType::Plus:
            m_planBadge->setText(tr("VPN Plus"));
            setStyleProperty(m_planBadge, "plan", QStringLiteral("plus"));
            m_planTitle->setText(tr("VPN Plus"));
            m_planText->setText(tr("This app is an unofficial front-end for the Proton VPN CLI, so it can only do what "
                                   "the CLI allows your account. On VPN Plus, the CLI allows every feature in this app, "
                                   "including:"));
            break;

        default:
            setStyleProperty(m_planBadge, "plan", QString());
            m_planTitle->setText(RatingFormat::none());
            m_planText->setText(tr("This app is an unofficial front-end for the Proton VPN CLI. What the CLI allows "
                                   "your account shows here once it reports your plan."));
            break;
    }
    const bool known = type == AccountType::Free || type == AccountType::Plus;
    m_planBadge->setVisible(known);
    m_featureList->setVisible(known);
    m_planFooter->setVisible(type == AccountType::Free);
    const QPixmap icon = featureIcon(type);
    for (QLabel* label : m_featureIcons)
    {
        label->setPixmap(icon);
    }
    fitButtons();
}
