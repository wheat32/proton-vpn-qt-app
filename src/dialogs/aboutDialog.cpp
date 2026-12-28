#include "aboutDialog.h"

#include "../appVersion.h"
#include "../browser.h"
#include "../geoUtils.h"
#include "../cli/platformUtils.h"
#include "../widgets/styleUtils.h"
#include "../widgets/svgLabel.h"

#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>
#include <QVersionNumber>

#include <algorithm>

namespace
{
constexpr int DIALOG_WIDTH        = 520;
constexpr int DIALOG_MIN_WIDTH    = 420;
// Room for the versions and links, with the rest a scroll away; never taller than the screen.
constexpr int DIALOG_HEIGHT       = 700;
constexpr int DIALOG_MIN_HEIGHT   = 400;
constexpr int CONTENT_MARGIN      = 20;
constexpr int CONTENT_SPACING     = 8;
constexpr int SECTION_TOP_SPACING = 10;
constexpr int LOGO_SIZE           = 72;
constexpr int HERO_SPACING        = 6;
constexpr int ROW_H_MARGIN        = 16;
constexpr int ROW_V_MARGIN        = 10;
constexpr int ROW_SPACING         = 12;
constexpr int VALUE_SPACING       = 2;
constexpr int LINK_ICON           = 14;
constexpr int BUTTON_BAR_V_MARGIN = 12;
// How long the Copy button says it copied.
constexpr int COPIED_MS           = 2000;
// The links' arrows: muted, readable on either theme's cards.
constexpr QColor LINK_ARROW(0x88, 0x88, 0xaa);

const QString PROJECT_URL       = QStringLiteral("https://github.com/wheat32/proton-vpn-qt-app");
const QString ISSUES_URL        = PROJECT_URL + QStringLiteral("/issues");
const QString RELEASES_URL      = PROJECT_URL + QStringLiteral("/releases");
const QString LICENSE_URL       = PROJECT_URL + QStringLiteral("/blob/main/LICENSE");
const QString AUTHOR_URL        = QStringLiteral("https://github.com/wheat32");
const QString QT_URL            = QStringLiteral("https://www.qt.io/");
const QString CLI_URL           = QStringLiteral("https://protonvpn.com/support/linux-vpn-tool/");
const QString ICONS_URL         = QStringLiteral("https://icons.getbootstrap.com/");
const QString FLAGS_URL         = QStringLiteral("https://github.com/lipis/flag-icons");
const QString NATURAL_EARTH_URL = QStringLiteral("https://www.naturalearthdata.com/");

// packageTypeName() is English, for the log.
QString packageName()
{
    if (isRunningAsFlatpak() == true)
    {
        return QStringLiteral("Flatpak");
    }
    if (isRunningAsAppImage() == true)
    {
        return QStringLiteral("AppImage");
    }
    //: Installed from the distribution's packages, or built from source.
    return QCoreApplication::translate("AboutDialog", "System package");
}

QString link(const QString& url, const QString& text)
{
    return QStringLiteral("<a href=\"%1\">%2</a>").arg(url, text.toHtmlEscaped());
}

void addSectionHeader(QWidget* parent, QBoxLayout* layout, const QString& title)
{
    QLabel* header = new QLabel(QLocale().toUpper(title), parent);
    header->setObjectName(QStringLiteral("appSectionHeader"));
    layout->addWidget(header);
}

QVBoxLayout* addCard(QWidget* parent, QVBoxLayout* layout)
{
    QWidget* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("infoCard"));
    QVBoxLayout* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);
    layout->addWidget(card);
    return cardLayout;
}

void addDivider(QVBoxLayout* cardLayout)
{
    if (cardLayout->count() == 0) return;
    QFrame* divider = new QFrame(cardLayout->parentWidget());
    divider->setFrameShape(QFrame::HLine);
    divider->setObjectName(QStringLiteral("divider"));
    cardLayout->addWidget(divider);
}

// A "name ... value" row, with an optional note under the value. A value with
// links opens them in the browser.
QLabel* addInfoRow(QVBoxLayout* cardLayout, const QString& name, const QString& value, const QString& note,
                   QWidget* dialog)
{
    addDivider(cardLayout);
    QWidget* row = new QWidget(cardLayout->parentWidget());
    row->setObjectName(QStringLiteral("infoRow"));
    QHBoxLayout* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(ROW_H_MARGIN, ROW_V_MARGIN, ROW_H_MARGIN, ROW_V_MARGIN);
    rowLayout->setSpacing(ROW_SPACING);
    QLabel* nameLabel = new QLabel(name, row);
    nameLabel->setObjectName(QStringLiteral("infoKey"));
    rowLayout->addWidget(nameLabel, 0, Qt::AlignTop);
    rowLayout->addStretch();

    QVBoxLayout* valueColumn = new QVBoxLayout();
    valueColumn->setSpacing(VALUE_SPACING);
    QLabel* valueLabel = new QLabel(value, row);
    valueLabel->setObjectName(QStringLiteral("infoValue"));
    valueLabel->setAlignment(Qt::AlignRight);
    if (value.contains(QStringLiteral("<a ")) == true)
    {
        valueLabel->setTextFormat(Qt::RichText);
        valueLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
        QObject::connect(valueLabel, &QLabel::linkActivated, dialog, [dialog](const QString& url)
        {
            Browser::open(url, dialog);
        });
    }
    else
    {
        valueLabel->setTextFormat(Qt::PlainText);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    }
    valueColumn->addWidget(valueLabel);
    if (note.isEmpty() == false)
    {
        QLabel* noteLabel = new QLabel(note, row);
        noteLabel->setObjectName(QStringLiteral("settingsDesc"));
        noteLabel->setAlignment(Qt::AlignRight);
        valueColumn->addWidget(noteLabel);
    }
    rowLayout->addLayout(valueColumn);
    cardLayout->addWidget(row);
    return valueLabel;
}

// A row of wrapped text across the card.
QLabel* addTextRow(QVBoxLayout* cardLayout, const QString& text)
{
    addDivider(cardLayout);
    QWidget* row = new QWidget(cardLayout->parentWidget());
    row->setObjectName(QStringLiteral("infoRow"));
    QVBoxLayout* rowLayout = new QVBoxLayout(row);
    rowLayout->setContentsMargins(ROW_H_MARGIN, ROW_V_MARGIN, ROW_H_MARGIN, ROW_V_MARGIN);
    QLabel* label = new QLabel(text, row);
    label->setObjectName(QStringLiteral("settingsDesc"));
    label->setWordWrap(true);
    rowLayout->addWidget(label);
    cardLayout->addWidget(row);
    return label;
}

// A row that opens a page in the browser.
QPushButton* addLinkRow(QVBoxLayout* cardLayout, const QString& title, const QString& url, QWidget* dialog)
{
    addDivider(cardLayout);
    QPushButton* row = new QPushButton(cardLayout->parentWidget());
    row->setObjectName(QStringLiteral("linkRow"));
    row->setCursor(Qt::PointingHandCursor);
    row->setAccessibleName(title);
    row->setToolTip(url);
    QHBoxLayout* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(ROW_H_MARGIN, ROW_V_MARGIN, ROW_H_MARGIN, ROW_V_MARGIN);
    QLabel* titleLabel = new QLabel(title, row);
    titleLabel->setObjectName(QStringLiteral("linkRowTitle"));
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    rowLayout->addWidget(titleLabel);
    rowLayout->addStretch();
    SvgLabel* arrow = new SvgLabel(QStringLiteral(":/assets/box-arrow-up-right.svg"), {LINK_ICON, LINK_ICON},
                                   LINK_ARROW, row);
    arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    rowLayout->addWidget(arrow);
    // A button sizes itself to its own text, of which it has none.
    row->setMinimumHeight(rowLayout->sizeHint().height());
    QObject::connect(row, &QPushButton::clicked, dialog, [url, dialog]()
    {
        Browser::open(url, dialog);
    });
    cardLayout->addWidget(row);
    return row;
}
} // namespace

AboutDialog::AboutDialog(const QString& installedCliVersion, QWidget* parent)
    : QDialog(parent)
{
    const AppVersion::Info& version = AppVersion::embedded();
    const QString appVersion = version.appVersion.isEmpty() == true ? tr("Unknown") : version.fullVersion();
    const QString cliVersionMin = version.cliTestedMin;
    const QString cliVersionMax = version.cliTestedMax;
    QString testedRange = tr("Unknown");
    if (cliVersionMin.isEmpty() == false && cliVersionMax.isEmpty() == false)
    {
        //: The CLI versions the app was tested with, e.g. "1.0.0 to 1.1.2".
        testedRange = tr("%1 to %2").arg(cliVersionMin, cliVersionMax);
    }
    else if (cliVersionMin.isEmpty() == false || cliVersionMax.isEmpty() == false)
    {
        testedRange = cliVersionMin.isEmpty() == false ? cliVersionMin : cliVersionMax;
    }

    setWindowTitle(tr("About ProtonVPN Qt App"));
    setModal(true);
    setMinimumSize(DIALOG_MIN_WIDTH, DIALOG_MIN_HEIGHT);
    resize(DIALOG_WIDTH, std::min(DIALOG_HEIGHT, screen()->availableGeometry().height()));

    QVBoxLayout* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    QScrollArea* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget* content = new QWidget(scroll);
    QVBoxLayout* layout = new QVBoxLayout(content);
    layout->setContentsMargins(CONTENT_MARGIN, CONTENT_MARGIN, CONTENT_MARGIN, CONTENT_MARGIN);
    layout->setSpacing(CONTENT_SPACING);
    scroll->setWidget(content);
    outer->addWidget(scroll, 1);

    //  The app: its logo, name, what it is, and its version
    {
        SvgLabel* logo = new SvgLabel(QStringLiteral(":/assets/proton-vpn-sign.svg"), {LOGO_SIZE, LOGO_SIZE},
                                      QColor(), content);
        layout->addWidget(logo, 0, Qt::AlignHCenter);
        layout->addSpacing(HERO_SPACING);
        QLabel* name = new QLabel(tr("ProtonVPN Qt App"), content);
        name->setObjectName(QStringLiteral("aboutTitle"));
        layout->addWidget(name, 0, Qt::AlignHCenter);
        QLabel* tagline = new QLabel(tr("An unofficial front-end for the Proton VPN CLI"), content);
        tagline->setObjectName(QStringLiteral("settingsDesc"));
        tagline->setAlignment(Qt::AlignHCenter);
        tagline->setWordWrap(true);
        layout->addWidget(tagline);
        layout->addSpacing(HERO_SPACING);
        QLabel* pill = new QLabel(appVersion, content);
        pill->setObjectName(QStringLiteral("versionPill"));
        pill->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(pill, 0, Qt::AlignHCenter);
    }

    //  Versions, with a button that copies them for a bug report
    QPushButton* copyBtn = nullptr;
    {
        layout->addSpacing(SECTION_TOP_SPACING);
        QHBoxLayout* headerRow = new QHBoxLayout();
        addSectionHeader(content, headerRow, tr("Versions"));
        headerRow->addStretch();
        copyBtn = new QPushButton(tr("Copy"), content);
        copyBtn->setObjectName(QStringLiteral("secondaryButton"));
        copyBtn->setCursor(Qt::PointingHandCursor);
        copyBtn->setToolTip(tr("Copy these versions and details of your system, for a bug report"));
        headerRow->addWidget(copyBtn);
        layout->addLayout(headerRow);
    }
    QVBoxLayout* versions = addCard(content, layout);
    addInfoRow(versions, tr("App"), appVersion, QString(), this);

    // The installed CLI, and whether it is one the app was tested with.
    QString cliStatus;
    QString cliWarning;
    if (installedCliVersion.isEmpty() == false)
    {
        const QVersionNumber installed = QVersionNumber::fromString(installedCliVersion);
        const QVersionNumber verMin    = QVersionNumber::fromString(cliVersionMin);
        const QVersionNumber verMax    = QVersionNumber::fromString(cliVersionMax);
        const bool tooOld = installed.isNull() == false && verMin.isNull() == false && installed < verMin;
        const bool tooNew = installed.isNull() == false && verMax.isNull() == false && installed > verMax;
        if (tooNew == true)
        {
            cliStatus = QStringLiteral("newer");
            cliWarning = tr("Your installed CLI (v%1) is newer than the tested range (%2). "
                              "Things may work fine, but you could encounter unexpected behavior.")
                             .arg(installedCliVersion, testedRange);
        }
        else if (tooOld == true)
        {
            cliStatus = QStringLiteral("older");
            cliWarning = tr("Your installed CLI (v%1) is older than the tested range (%2). "
                              "Some features may not work correctly. Consider upgrading the CLI.")
                             .arg(installedCliVersion, testedRange);
        }
    }
    QLabel* cliValue = addInfoRow(versions, tr("Proton VPN CLI"),
                                  installedCliVersion.isEmpty() == true ? tr("Unknown") : installedCliVersion,
                                  QString(), this);
    if (cliWarning.isEmpty() == false)
    {
        setStyleProperty(cliValue, "status", cliStatus);
        QLabel* warning = addTextRow(versions, cliWarning);
        warning->setObjectName(QStringLiteral("cliWarning"));
        setStyleProperty(warning, "status", cliStatus);
    }
    addInfoRow(versions, tr("Tested With CLI"), testedRange, QString(), this);
    addInfoRow(versions, tr("Qt"), QString::fromLatin1(qVersion()), QString(), this);
    addInfoRow(versions, tr("Package"), packageName(), QString(), this);

    // English, whatever the app's language: it is for the developer to read.
    const QString details = QStringList{
        QStringLiteral("ProtonVPN Qt App %1").arg(version.fullVersion()),
        QStringLiteral("Proton VPN CLI: %1 (tested with %2 to %3)")
            .arg(installedCliVersion.isEmpty() == true ? QStringLiteral("unknown") : installedCliVersion,
                 cliVersionMin, cliVersionMax),
        QStringLiteral("Qt: %1").arg(QString::fromLatin1(qVersion())),
        QStringLiteral("Package: %1").arg(packageTypeName()),
        QStringLiteral("OS: %1, kernel %2").arg(QSysInfo::prettyProductName(), QSysInfo::kernelVersion()),
        QStringLiteral("Desktop: %1 (%2)").arg(qEnvironmentVariable("XDG_CURRENT_DESKTOP", QStringLiteral("unknown")),
                                               qEnvironmentVariable("XDG_SESSION_TYPE", QStringLiteral("unknown"))),
    }.join(QLatin1Char('\n'));
    connect(copyBtn, &QPushButton::clicked, this, [copyBtn, details]()
    {
        QGuiApplication::clipboard()->setText(details);
        copyBtn->setText(tr("Copied"));
        QTimer::singleShot(COPIED_MS, copyBtn, [copyBtn]()
        {
            copyBtn->setText(tr("Copy"));
        });
    });

    //  Links
    layout->addSpacing(SECTION_TOP_SPACING);
    addSectionHeader(content, layout, tr("Links"));
    QVBoxLayout* links = addCard(content, layout);
    QPushButton* firstLink = addLinkRow(links, tr("Project Page"), PROJECT_URL, this);
    addLinkRow(links, tr("Report a Problem"), ISSUES_URL, this);
    QPushButton* lastLink = addLinkRow(links, tr("Release Notes"), RELEASES_URL, this);
    // Their hover color stays inside the card's rounded corners.
    setStyleProperty(firstLink, "position", QStringLiteral("first"));
    setStyleProperty(lastLink, "position", QStringLiteral("last"));

    //  Credits
    layout->addSpacing(SECTION_TOP_SPACING);
    addSectionHeader(content, layout, tr("Credits"));
    QVBoxLayout* credits = addCard(content, layout);
    addInfoRow(credits, tr("Author"), link(AUTHOR_URL, QStringLiteral("Nicholas Page")), QString(), this);
    addInfoRow(credits, tr("Built With"), link(QT_URL, QStringLiteral("Qt 6")), QString(), this);
    addInfoRow(credits, tr("VPN"), link(CLI_URL, tr("Proton VPN Linux CLI")), QString(), this);
    addInfoRow(credits, tr("Icons"), link(ICONS_URL, QStringLiteral("Bootstrap Icons")), tr("MIT License"), this);
    //: The flag-icons collection and the name of who made it.
    const QString flags = tr("flag-icons by %1").arg(QStringLiteral("Panayiotis Lipiridis"));
    addInfoRow(credits, tr("Country Flags"), link(FLAGS_URL, flags), tr("MIT License"), this);
    addInfoRow(credits, tr("Map Data"), link(NATURAL_EARTH_URL, QStringLiteral("Natural Earth")),
               tr("Public domain"), this);

    //  Legal
    layout->addSpacing(SECTION_TOP_SPACING);
    addSectionHeader(content, layout, tr("Legal"));
    QVBoxLayout* legal = addCard(content, layout);
    addInfoRow(legal, tr("License"), link(LICENSE_URL, tr("GNU GPL 3.0")), QString(), this);
    addTextRow(legal, tr("This project is not affiliated with, endorsed by, or supported by Proton AG in any way. "
                           "Proton VPN and the Proton logo are trademarks of Proton AG."));
    addTextRow(legal, tr("This software is provided as-is, without warranty of any kind. Use at your own risk."));
    layout->addStretch();

    //  Close, below what scrolls, with a line between them
    QWidget* buttonBar = new QWidget(this);
    buttonBar->setObjectName(QStringLiteral("buttonBar"));
    buttonBar->setAttribute(Qt::WA_StyledBackground);
    QHBoxLayout* buttons = new QHBoxLayout(buttonBar);
    buttons->setContentsMargins(CONTENT_MARGIN, BUTTON_BAR_V_MARGIN, CONTENT_MARGIN, BUTTON_BAR_V_MARGIN);
    buttons->addStretch();
    QPushButton* closeBtn = new QPushButton(tr("Close"), buttonBar);
    closeBtn->setObjectName(QStringLiteral("dialogButton"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setDefault(true);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(closeBtn);
    outer->addWidget(buttonBar);
}
