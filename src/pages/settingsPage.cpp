#include "settingsPage.h"
#include "../appConfig.h"
#include "../appVersion.h"
#include "../motionPreference.h"
#include "../cli/cliSettings.h"
#include "../connectionHistory.h"
#include "../debug.h"
#include "../favoritesManager.h"
#include "../fileLogger.h"
#include "../geoUtils.h"
#include "../themeManager.h"
#include "../uiHelpers.h"
#include "../cli/platformUtils.h"
#include "../quickSettingIds.h"
#include "../rating/ratingStore.h"
#include "../dialogs/aboutDialog.h"
#include "../dialogs/natpmpcDialog.h"
#include "../dialogs/reconnectDialog.h"
#include "../dialogs/startupServerDialog.h"
#include "../widgets/cliSettingControls.h"
#include "../widgets/globeAnimationCombo.h"
#include "../widgets/numberSpinner.h"
#include "../widgets/pixmapCache.h"
#include "../widgets/collapsibleSection.h"
#include "../widgets/plusDivider.h"
#include "../widgets/styleUtils.h"
#include "../widgets/quickSettingsMenu.h"
#include "../widgets/styledComboBox.h"
#include "../widgets/toastNotification.h"
#include "../widgets/toggleWithStatus.h"

#include <algorithm>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadioButton>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QToolButton>
#include <QScrollArea>
#include <QSvgRenderer>
#include <QSystemTrayIcon>
#include <QVBoxLayout>
#include <tuple>

namespace
{
// makeTextCol
constexpr int TEXT_COL_SPACING              = 2;
constexpr int DESC_FONT_MIN_SIZE            = 7;
constexpr int DESC_FONT_REDUCTION           = 1;

// makeToggleRow / makeComboRow
constexpr int SETTING_ROW_H_MARGIN          = 16;
constexpr int SETTING_ROW_V_MARGIN          = 12;
constexpr int SETTING_ROW_SPACING           = 16;
constexpr int COMBO_MIN_WIDTH               = 160;
constexpr int DNS_ADDR_BOT_MARGIN           = 12;
// Under the custom DNS row: tighter than a row's usual margin, as the server
// field sits right below.
constexpr int DNS_ROW_BOT_MARGIN            = 4;
// The least room a row's text keeps beside a dropdown or a button; with less,
// the control goes under the text (see SettingsPage::fitRows()).
constexpr int TEXT_BESIDE_CONTROL           = 200;

// The page, and the column each section's cards stand in, which stays
// readable in a wide window (as on the Account page).
constexpr int PAGE_MARGIN                   = 16;
constexpr int CONTENT_MAX_WIDTH             = 680;
constexpr int CARD_BORDER                   = 1;
// Between a section header and its card, and the room before the next header.
constexpr int SECTION_SPACING               = 8;
constexpr int SECTION_GAP                   = 14;
constexpr int TITLE_SPACING                 = 12;
constexpr int HEADER_BUTTON_SIZE            = 30;
constexpr int NOTE_SPACING                  = 12;
// From this page width on, the segmented control under the title gives way to
// a list of the sections down the left.
constexpr int WIDE_LAYOUT_MIN_WIDTH         = 900;
constexpr int WIDE_NAV_WIDTH                = 180;
constexpr int NAV_PADDING                   = 3;
constexpr int NAV_SPACING                   = 2;
constexpr int NAV_ICON_SIZE                 = 16;
// The list's icons: muted, and in the accent color for the section shown.
constexpr QColor NAV_ICON_COLOR(0x88, 0x88, 0xaa);
constexpr QColor NAV_ICON_CHECKED(0x7b, 0x61, 0xff);
// The Advanced sections' header.
constexpr int ADVANCED_HEADER_H_MARGIN      = 16;
constexpr int ADVANCED_HEADER_V_MARGIN      = 12;
// Around the settings inside an open Advanced panel.
constexpr int ADVANCED_PADDING              = 12;

// Rows that belong to the row above them (auto-connect under launch on
// startup, its server under auto-connect): indented, and close under it.
constexpr int AUTOSTART_SUB_LEFT_MARGIN     = 32;
constexpr int SERVER_ROW_LEFT_MARGIN        = 48;
constexpr int SUB_ROW_TOP_MARGIN            = 0;
// The auto-connect server button: its flag (4:3, as flags are) with a gap
// after it, the button's own spacing before the text being a pixel or two,
// and its text cut short past this.
constexpr int SERVER_FLAG_WIDTH             = 20;
constexpr int SERVER_FLAG_HEIGHT            = 15;
constexpr int SERVER_FLAG_GAP               = 6;
constexpr int SERVER_BUTTON_TEXT_MAX_WIDTH  = 280;
constexpr int SPINNER_INTERVAL_MS           = 200;

// kill switch sub-panel
constexpr int KS_OPTION_V_MARGIN            = 10;
constexpr int KS_OPTION_H_SPACING          = 10;
constexpr int KS_SUBPANEL_H_MARGIN          = 16;
constexpr int KS_SUBPANEL_BOT_MARGIN        = 12;
constexpr int KS_TEXT_COL_SPACING           = 2;

// port forwarding row
constexpr int PORT_ROW_H_MARGIN             = 16;
constexpr int PORT_ROW_BOT_MARGIN           = 12;
constexpr int PORT_ROW_SPACING              = 8;
constexpr int PORT_COPY_ICON_SIZE           = 16;
constexpr int PORT_COPY_BTN_W              = 34;
constexpr int PORT_COPY_BTN_H              = 30;
constexpr int PORT_FONT_SIZE_BOOST          = 1;

// The About row: the app's logo beside its name and version.
constexpr int ABOUT_LOGO_SIZE               = 40;
constexpr int ABOUT_SPACING                 = 14;
constexpr int ABOUT_NAME_SPACING            = 3;

// The theme tiles: a small picture of each theme above its name.
constexpr int THEME_ROW_SPACING             = 12;
constexpr int THEME_TILE_SPACING            = 10;
constexpr int THEME_TILE_PADDING            = 6;
constexpr int THEME_TILE_MIN_WIDTH          = 84;
constexpr int THEME_TILE_MAX_WIDTH          = 150;
constexpr int THEME_PREVIEW_HEIGHT          = 56;

// The Connection Status Checks choices, in the order the combo lists them.
constexpr AppConfig::StatusCheck STATUS_CHECK_CHOICES[] = {
    AppConfig::StatusCheck::Frequent,
    AppConfig::StatusCheck::Balanced,
    AppConfig::StatusCheck::Relaxed,
    AppConfig::StatusCheck::Off,
};

// The Latency Measurement choices, in the order the combo lists them.
constexpr AppConfig::MeasurementSpeed MEASUREMENT_SPEED_CHOICES[] = {
    AppConfig::MeasurementSpeed::Fast,
    AppConfig::MeasurementSpeed::Balanced,
    AppConfig::MeasurementSpeed::Thorough,
};

// theme combo indices
constexpr int THEME_IDX_SYSTEM              = 0;
constexpr int THEME_IDX_DARK                = 1;
constexpr int THEME_IDX_LIGHT               = 2;

constexpr int RECENT_CONNECTIONS_MAX = 20;

constexpr int DNS_APPLY_BTN_HEIGHT          = 28;

// updatePlusSectionState
constexpr double PLUS_SECTION_DISABLED_OPACITY = 0.45;

#ifdef QT_DEBUG
constexpr bool DRY_RUN_MODE = true;
#else
constexpr bool DRY_RUN_MODE = false;
#endif

QWidget* makeTextCol(QWidget* parent, const QString& label, const QString& desc)
{
    QWidget* w = new QWidget(parent);
    w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    QVBoxLayout* col = new QVBoxLayout(w);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(TEXT_COL_SPACING);
    QLabel* nameL = new QLabel(label, w);
    nameL->setObjectName(QStringLiteral("infoKey"));
    col->addWidget(nameL);
    if (desc.isEmpty() == false)
    {
        QLabel* descL = new QLabel(desc, w);
        descL->setObjectName(QStringLiteral("settingsDesc"));
        descL->setWordWrap(true);
        descL->setOpenExternalLinks(true);
        descL->setTextInteractionFlags(Qt::TextBrowserInteraction);
        QFont f = descL->font();
        f.setPointSize(qMax(f.pointSize() - DESC_FONT_REDUCTION, DESC_FONT_MIN_SIZE));
        descL->setFont(f);
        col->addWidget(descL);
    }
    return w;
}

// A setting row: its name and description on the left, and on the right
// whatever control the caller adds to the returned layout (or under them: see
// SettingsPage::fitRows()).
std::pair<QWidget*, QBoxLayout*> makeSettingRow(QWidget* parent, const QString& label, const QString& desc)
{
    QWidget* row = new QWidget(parent);
    QBoxLayout* rl = new QBoxLayout(QBoxLayout::LeftToRight, row);
    rl->setContentsMargins(SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN,
                           SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN);
    rl->setSpacing(SETTING_ROW_SPACING);
    rl->addWidget(makeTextCol(row, label, desc), 1);
    return {row, rl};
}

// A row's control beside its text, or under it when there is not room.
void placeControl(QBoxLayout* row, QWidget* control, const bool beside)
{
    const QBoxLayout::Direction direction = beside == true ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (row->direction() == direction) return;
    row->setDirection(direction);
    row->setAlignment(control, beside == true ? Qt::Alignment() : Qt::AlignLeft);
}

// The stylesheet gives every widget the window's color, so the plain
// containers (rows, text columns and the like) would hide the cards they sit
// on. Marked, they are transparent (style.qss). Widgets with insides of their
// own, such as dropdowns, are left as they are.
void markContainers(QWidget* parent)
{
    const QList<QWidget*> children = parent->findChildren<QWidget*>(Qt::FindDirectChildrenOnly);
    for (QWidget* child : children)
    {
        const bool plain = child->metaObject() == &QWidget::staticMetaObject;
        if (plain == true)
        {
            child->setProperty("container", true);
            if (child->testAttribute(Qt::WA_WState_Polished) == true)
            {
                setStyleProperty(child, "container", true);
            }
        }
        const bool holdsRows = plain == true || qobject_cast<QScrollArea*>(child) != nullptr
                            || qobject_cast<QStackedWidget*>(child) != nullptr
                            || qobject_cast<CollapsibleSection*>(child) != nullptr;
        if (holdsRows == true)
        {
            markContainers(child);
        }
    }
}

// The colors a theme preview is drawn in: each theme's own.
struct PreviewColors
{
    QColor window;
    QColor sidebar;
    QColor card;
    QColor line;
    QColor text;
};
constexpr PreviewColors DARK_PREVIEW = {
    .window = QColor(0x1a, 0x1a, 0x2e), .sidebar = QColor(0x13, 0x13, 0x22), .card = QColor(0x25, 0x25, 0x3d),
    .line = QColor(0x3a, 0x3a, 0x55), .text = QColor(0x99, 0x99, 0xbb)};
constexpr PreviewColors LIGHT_PREVIEW = {
    .window = QColor(0xf0, 0xf0, 0xf5), .sidebar = QColor(0xe2, 0xe2, 0xec), .card = QColor(0xff, 0xff, 0xff),
    .line = QColor(0xc8, 0xc8, 0xd8), .text = QColor(0xa8, 0xa8, 0xbc)};
constexpr QColor PREVIEW_ACCENT(0x6d, 0x4a, 0xff);
constexpr QColor PREVIEW_KNOB(0xff, 0xff, 0xff);

// A small picture of one theme, for its tile: the window with its sidebar,
// and a card holding two lines of text and a switch. System shows dark and
// light side by side.
class ThemePreview : public QWidget
{
public:
    enum class Look { System, Dark, Light };

    ThemePreview(const Look look, QWidget* parent) : QWidget(parent), m_look(look)
    {
        setObjectName(QStringLiteral("themePreview"));
        setFixedHeight(THEME_PREVIEW_HEIGHT);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF frame = QRectF(rect()).adjusted(HALF_PIXEL, HALF_PIXEL, -HALF_PIXEL, -HALF_PIXEL);
        QPainterPath outline;
        outline.addRoundedRect(frame, RADIUS, RADIUS);
        if (m_look == Look::System)
        {
            // Dark above the diagonal, light below it.
            QPainterPath darkPart;
            darkPart.moveTo(frame.topLeft());
            darkPart.lineTo(frame.topRight());
            darkPart.lineTo(frame.bottomLeft());
            darkPart.closeSubpath();
            painter.save();
            painter.setClipPath(outline.intersected(darkPart));
            paintLook(painter, frame, DARK_PREVIEW);
            painter.restore();
            painter.save();
            painter.setClipPath(outline.subtracted(darkPart));
            paintLook(painter, frame, LIGHT_PREVIEW);
            painter.restore();
        }
        else
        {
            painter.save();
            painter.setClipPath(outline);
            paintLook(painter, frame, m_look == Look::Dark ? DARK_PREVIEW : LIGHT_PREVIEW);
            painter.restore();
        }
        painter.setPen(QPen(m_look == Look::Light ? LIGHT_PREVIEW.line : DARK_PREVIEW.line, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(outline);
    }

private:
    static constexpr qreal HALF_PIXEL    = 0.5;
    static constexpr qreal RADIUS        = 6.0;
    static constexpr qreal CARD_RADIUS   = 3.0;
    // As shares of the picture, or of its card.
    static constexpr qreal SIDEBAR_WIDTH = 0.16;
    static constexpr qreal CARD_LEFT     = 0.26;
    static constexpr qreal CARD_TOP      = 0.24;
    static constexpr qreal CARD_WIDTH    = 0.64;
    static constexpr qreal CARD_HEIGHT   = 0.52;
    static constexpr qreal TEXT_LEFT     = 0.10;
    static constexpr qreal TEXT_HEIGHT   = 0.14;
    static constexpr qreal LINE_ONE_TOP  = 0.28;
    static constexpr qreal LINE_ONE_LEN  = 0.42;
    static constexpr qreal LINE_TWO_TOP  = 0.58;
    static constexpr qreal LINE_TWO_LEN  = 0.26;
    static constexpr qreal SWITCH_RIGHT  = 0.08;
    static constexpr qreal SWITCH_WIDTH  = 0.20;
    static constexpr qreal SWITCH_HEIGHT = 0.30;
    static constexpr qreal KNOB_INSET    = 0.18;
    static constexpr qreal HALF          = 0.5;

    static void paintLook(QPainter& painter, const QRectF& frame, const PreviewColors& colors)
    {
        painter.fillRect(frame, colors.window);
        painter.fillRect(QRectF(frame.left(), frame.top(), frame.width() * SIDEBAR_WIDTH, frame.height()),
                         colors.sidebar);

        const QRectF card(frame.left() + frame.width() * CARD_LEFT, frame.top() + frame.height() * CARD_TOP,
                          frame.width() * CARD_WIDTH, frame.height() * CARD_HEIGHT);
        painter.setPen(QPen(colors.line, 1));
        painter.setBrush(colors.card);
        painter.drawRoundedRect(card, CARD_RADIUS, CARD_RADIUS);

        const qreal lineHeight = card.height() * TEXT_HEIGHT;
        const qreal textLeft = card.left() + card.width() * TEXT_LEFT;
        painter.setPen(Qt::NoPen);
        painter.setBrush(colors.text);
        painter.drawRoundedRect(QRectF(textLeft, card.top() + card.height() * LINE_ONE_TOP,
                                       card.width() * LINE_ONE_LEN, lineHeight),
                                lineHeight * HALF, lineHeight * HALF);
        painter.drawRoundedRect(QRectF(textLeft, card.top() + card.height() * LINE_TWO_TOP,
                                       card.width() * LINE_TWO_LEN, lineHeight),
                                lineHeight * HALF, lineHeight * HALF);

        const qreal switchHeight = card.height() * SWITCH_HEIGHT;
        const QRectF toggle(card.right() - card.width() * (SWITCH_RIGHT + SWITCH_WIDTH),
                            card.center().y() - switchHeight * HALF, card.width() * SWITCH_WIDTH, switchHeight);
        painter.setBrush(PREVIEW_ACCENT);
        painter.drawRoundedRect(toggle, switchHeight * HALF, switchHeight * HALF);
        const qreal inset = switchHeight * KNOB_INSET;
        const qreal knob = switchHeight - 2 * inset;
        painter.setBrush(PREVIEW_KNOB);
        painter.drawEllipse(QRectF(toggle.right() - inset - knob, toggle.top() + inset, knob, knob));
    }

    Look m_look;
};
} // namespace

// ============================================================
// SettingsPage helpers
// ============================================================

void SettingsPage::addDivider(QVBoxLayout* layout, QWidget* parent)
{
    QFrame* div = new QFrame(parent);
    div->setFrameShape(QFrame::HLine);
    div->setObjectName(QStringLiteral("divider"));
    layout->addWidget(div);
}

void SettingsPage::maybeWarnReconnect(const QString& cliOutput)
{
    // The CLI emits phrases like "please establish a new VPN connection for
    // changes to take effect" when a reconnect is required.
    // Only warn when we are actually connected so the message is relevant.
    const bool needsReconnect =
        cliOutput.contains(QStringLiteral("new VPN connection"), Qt::CaseInsensitive) ||
        cliOutput.contains(QStringLiteral("establish a new"), Qt::CaseInsensitive);

    if (needsReconnect == false) return;
    if (m_manager->currentState() != VpnState::Connected) return;

    QMessageBox mb(this);
    mb.setWindowTitle(tr("Reconnect Required"));
    mb.setIcon(QMessageBox::Information);
    mb.setText(tr("This setting change will only take effect after reconnecting to the VPN."));
    mb.setStandardButtons(QMessageBox::Ok);
    mb.exec();
}

void SettingsPage::showReconnectDialog(const QString& settingLabel,
                                       const std::function<void()>& onAccept)
{
    if (ReconnectDialog::confirm(settingLabel, this) == true)
    {
        onAccept();
    }
}

void SettingsPage::addQuickSetting(const QuickSettingSource& source)
{
    m_quickSettingSources.append(source);

    // Right-clicking anywhere on the row brings up the menu, its labels
    // included: they would otherwise offer to copy their text and links.
    source.row->setContextMenuPolicy(Qt::CustomContextMenu);
    const QList<QLabel*> labels = source.row->findChildren<QLabel*>();
    for (QLabel* label : labels)
    {
        label->setContextMenuPolicy(Qt::NoContextMenu);
    }
    connect(source.row, &QWidget::customContextMenuRequested, this,
            [this, id = source.id, row = source.row](const QPoint& pos)
    {
        if (QuickSettingsMenu::exec(id, row->mapToGlobal(pos), this) == true)
        {
            emit quickSettingsChanged();
        }
    });
}

QWidget* SettingsPage::makeToggleRow(QWidget* parent, const QString& label,
                                     const QString& desc, const QString& cliKey,
                                     const QString& onValue, const bool requiresReconnect)
{
    auto [row, rl] = makeSettingRow(parent, label, desc);
    ToggleWithStatus* toggle = new ToggleWithStatus(row);
    rl->addWidget(toggle, 0);
    m_cliControls->addToggle(toggle, label, cliKey, onValue, requiresReconnect);
    return row;
}

QWidget* SettingsPage::makeComboRow(QWidget* parent, const QString& label,
                                    const QString& desc, const QString& cliKey,
                                    const QStringList& labels, const QStringList& cliValues,
                                    const bool requiresReconnect)
{
    auto [row, rl] = makeSettingRow(parent, label, desc);
    StyledComboBox* combo = new StyledComboBox(row);
    combo->addItems(labels);
    combo->setMinimumWidth(COMBO_MIN_WIDTH);
    rl->addWidget(combo, 0);
    fitRow(rl, combo);
    m_cliControls->addCombo(combo, label, cliKey, cliValues, requiresReconnect);
    return row;
}

// ============================================================
// Sections
// ============================================================

// A section: a scroll area holding a column of cards no wider than
// CONTENT_MAX_WIDTH, centered in it, and its button in the section switcher.
std::pair<QWidget*, QVBoxLayout*> SettingsPage::addSection(const QString& name, const QString& iconResource)
{
    QScrollArea* scroll = new QScrollArea(m_sections);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setAccessibleName(name);
    scroll->viewport()->installEventFilter(this);

    QWidget* surface = new QWidget(scroll);
    QHBoxLayout* surfaceLayout = new QHBoxLayout(surface);
    surfaceLayout->setContentsMargins(PAGE_MARGIN, 0, PAGE_MARGIN, PAGE_MARGIN);
    QWidget* column = new QWidget(surface);
    column->setMaximumWidth(CONTENT_MAX_WIDTH);
    surfaceLayout->addWidget(column);
    scroll->setWidget(surface);

    QVBoxLayout* layout = new QVBoxLayout(column);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(SECTION_SPACING);
    const int index = m_sections->addWidget(scroll);

    QPushButton* button = new QPushButton(name, m_nav);
    button->setObjectName(QStringLiteral("settingsNavButton"));
    button->setCheckable(true);
    button->setCursor(Qt::PointingHandCursor);
    button->setChecked(index == 0);
    m_navGroup->addButton(button, index);
    m_navLayout->addWidget(button, 1);
    // Shown in the list only: the segmented control has no room for them.
    QIcon icon;
    icon.addPixmap(GeoUtils::svgPixmap(iconResource, NAV_ICON_SIZE, NAV_ICON_SIZE, NAV_ICON_COLOR),
                   QIcon::Normal, QIcon::Off);
    icon.addPixmap(GeoUtils::svgPixmap(iconResource, NAV_ICON_SIZE, NAV_ICON_SIZE, NAV_ICON_CHECKED),
                   QIcon::Normal, QIcon::On);
    m_navIcons.append(icon);
    return {column, layout};
}

// static
void SettingsPage::addSectionHeader(QWidget* parent, QVBoxLayout* layout, const QString& title)
{
    if (layout->count() > 0)
    {
        layout->addSpacing(SECTION_GAP);
    }
    QLabel* header = new QLabel(QLocale().toUpper(title), parent);
    header->setObjectName(QStringLiteral("appSectionHeader"));
    layout->addWidget(header);
}

// static
std::pair<QWidget*, QVBoxLayout*> SettingsPage::addSectionCard(QWidget* parent, QVBoxLayout* layout)
{
    QWidget* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("infoCard"));
    QVBoxLayout* cl = new QVBoxLayout(card);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    layout->addWidget(card);
    return {card, cl};
}

// The settings only Plus members can change, after a PlusDivider that a free
// account sees them folded away under (see updatePlusSectionState()).
// Returns the divider, and the widget and layout the settings go in.
std::tuple<PlusDivider*, QWidget*, QVBoxLayout*> SettingsPage::addPlusSection(QWidget* parent, QVBoxLayout* layout)
{
    layout->addSpacing(SECTION_GAP);
    PlusDivider* divider = new PlusDivider(parent);
    connect(divider, &PlusDivider::expandedChanged, this, &SettingsPage::updatePlusSectionState);
    layout->addWidget(divider);

    QWidget* section = new QWidget(parent);
    QVBoxLayout* sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(SECTION_SPACING);
    layout->addWidget(section);
    return {divider, section, sectionLayout};
}

// A collapsed "Advanced" section at the end of `layout`, for the settings most
// people never need; `summary` says what it holds. Opening it scrolls it into
// view, since it opens below what is on screen.
CollapsibleSection* SettingsPage::addAdvancedSection(QWidget* parent, QVBoxLayout* layout, const QString& summary)
{
    CollapsibleSection* section = new CollapsibleSection(tr("Advanced"), parent);
    section->setHeaderMargins({ADVANCED_HEADER_H_MARGIN, ADVANCED_HEADER_V_MARGIN,
                               ADVANCED_HEADER_H_MARGIN, ADVANCED_HEADER_V_MARGIN});
    section->setSummary(summary);
    section->contentLayout()->setContentsMargins(ADVANCED_PADDING, ADVANCED_PADDING, ADVANCED_PADDING,
                                                 ADVANCED_PADDING);
    section->contentLayout()->setSpacing(SECTION_SPACING);
    layout->addSpacing(SECTION_GAP);
    layout->addWidget(section);

    connect(section, &CollapsibleSection::expandedChanged, this, [section](const bool expanded)
    {
        if (expanded == false) return;
        QScrollArea* area = nullptr;
        for (QWidget* w = section->parentWidget(); w != nullptr && area == nullptr; w = w->parentWidget())
        {
            area = qobject_cast<QScrollArea*>(w);
        }
        if (area == nullptr) return;
        // After the layout has grown to hold the content.
        QTimer::singleShot(0, area, [area, section]()
        {
            area->ensureWidgetVisible(section);
        });
    });
    return section;
}

void SettingsPage::fitRow(QBoxLayout* layout, QWidget* control)
{
    m_fitRows.append({.layout = layout, .control = control});
}

// Puts each wide control beside its row's text, or under it when the column
// is too narrow for both; and keeps the title's column lined up with the
// cards, whose scroll bar takes room on the right while it shows.
void SettingsPage::setSurfaceRightMargins(const int right) const
{
    for (int i = 0; i < m_sections->count(); ++i)
    {
        const QScrollArea* scroll = qobject_cast<QScrollArea*>(m_sections->widget(i));
        scroll->widget()->layout()->setContentsMargins(PAGE_MARGIN, 0, right, PAGE_MARGIN);
    }
}

void SettingsPage::fitRows()
{
    const QScrollArea* scroll = qobject_cast<QScrollArea*>(m_sections->currentWidget());
    if (scroll == nullptr) return;
    const int scrollBar = scroll->width() - scroll->viewport()->width();
    if (m_wideLayout == true)
    {
        // The list and the column centered together, the title over the list.
        const int needed = PAGE_MARGIN + WIDE_NAV_WIDTH + 2 * PAGE_MARGIN + CONTENT_MAX_WIDTH + scrollBar;
        const int spare = std::max(0, width() - needed);
        const int left = PAGE_MARGIN + spare / 2;
        m_bodyLayout->setContentsMargins(left, 0, 0, 0);
        m_topRow->setContentsMargins(left, PAGE_MARGIN, PAGE_MARGIN, SECTION_GAP);
        setSurfaceRightMargins(PAGE_MARGIN + spare - spare / 2);
    }
    else
    {
        m_bodyLayout->setContentsMargins(0, 0, 0, 0);
        // The title's column centered over the section's, beside its scroll bar.
        m_topRow->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN + scrollBar, SECTION_GAP);
        setSurfaceRightMargins(PAGE_MARGIN);
    }

    const int column = std::min(CONTENT_MAX_WIDTH, scroll->viewport()->width() - 2 * PAGE_MARGIN);
    const int inside = column - 2 * CARD_BORDER;
    for (const FitRow& row : m_fitRows)
    {
        const bool server = row.control == m_autoConnectServerButton;
        if (server == true)
        {
            // Judged by the server's whole name, which is shortened only under the text.
            m_serverButtonRoom = QWIDGETSIZE_MAX;
            updateAutoConnectServerButton();
        }
        const QMargins margins = row.layout->contentsMargins();
        int room = inside - margins.left() - margins.right();
        // An Advanced panel's outline and padding take room on both sides.
        for (const QWidget* w = row.control->parentWidget(); w != nullptr && w != this; w = w->parentWidget())
        {
            if (qobject_cast<const CollapsibleSection*>(w) != nullptr)
            {
                room -= 2 * (CARD_BORDER + ADVANCED_PADDING);
            }
        }
        const bool beside = TEXT_BESIDE_CONTROL + SETTING_ROW_SPACING + row.control->sizeHint().width() <= room;
        placeControl(row.layout, row.control, beside);
        if (server == true && beside == false)
        {
            m_serverButtonRoom = room;
            updateAutoConnectServerButton();
        }
    }
}

// App section: startup, the window and notifications, history, favorites,
// About with the update check, and the advanced settings (status checks,
// server measurements, logging).
void SettingsPage::buildAppSection()
{
    {
        using Section = QuickSettingSource::Section;
        using Kind = QuickSettingSource::Kind;
        auto [appContent, appContentLayout] = addSection(tr("App"), QStringLiteral(":/assets/gear.svg"));

        auto addHeader = [&](const QString& title)
        {
            addSectionHeader(appContent, appContentLayout, title);
        };

        auto makeAppCard = [&]() -> std::pair<QWidget*, QVBoxLayout*>
        {
            return addSectionCard(appContent, appContentLayout);
        };

        //  Section: Startup
        addHeader(tr("Startup"));
        auto [startupCard, startupLayout] = makeAppCard();

        bool startupFirst = true;
        auto addStartup = [&](QWidget* w)
        {
            if (startupFirst == false)
            {
                addDivider(startupLayout, startupCard);
            }
            startupFirst = false;
            startupLayout->addWidget(w);
        };

        {
            QBoxLayout* rl = nullptr;
            std::tie(m_autoStartRow, rl) = makeSettingRow(startupCard,
                                                          tr("Launch on Startup"),
                                                          tr("Start Proton VPN automatically when you log in."));
            m_autoStartToggle = new ToggleWithStatus(m_autoStartRow);
            m_autoStartToggle->setOn(autoStartEnabled(), false);
            connect(m_autoStartToggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                QString err;
                if (setAutoStart(on, err) == false)
                {
                    m_autoStartToggle->setOn(on == false, false);
                    // Whole sentences: not every language can slot the verb in.
                    QMessageBox::warning(this,
                                         tr("Auto-start Error"),
                                         on == true ? tr("Failed to enable auto-start:\n%1").arg(err)
                                                    : tr("Failed to disable auto-start:\n%1").arg(err));
                }
                else
                {
                    updateAutoConnectRowVisibility();
                }
            });
            rl->addWidget(m_autoStartToggle);
            addStartup(m_autoStartRow);
            addQuickSetting({.id = QuickSettingIds::LAUNCH_ON_STARTUP, .label = tr("Launch on Startup"),
                             .section = Section::App, .row = m_autoStartRow, .control = m_autoStartToggle});

            // Sub-row: indented auto-connect (no divider – belongs to the row above)
            QBoxLayout* acRl = nullptr;
            std::tie(m_autoConnectRow, acRl) = makeSettingRow(startupCard,
                                                              tr("Auto-connect on Startup"),
                                                              tr("Automatically connect to the VPN when the "
                                                                 "app starts."));
            acRl->setContentsMargins(AUTOSTART_SUB_LEFT_MARGIN, SUB_ROW_TOP_MARGIN,
                                     SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN);
            m_autoConnectToggle = new ToggleWithStatus(m_autoConnectRow);
            m_autoConnectToggle->setOn(AppConfig::instance().autoConnect(), false);
            connect(m_autoConnectToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setAutoConnect(on);
            });
            acRl->addWidget(m_autoConnectToggle);
            startupLayout->addWidget(m_autoConnectRow); // direct add – no divider above it
            addQuickSetting({.id = QuickSettingIds::AUTO_CONNECT, .label = tr("Auto-connect on Startup"),
                             .section = Section::App, .row = m_autoConnectRow, .control = m_autoConnectToggle});
            updateAutoConnectRowVisibility();

            // Sub-sub-row: indented server button (no divider – belongs to auto-connect)
            QBoxLayout* srvRl = nullptr;
            std::tie(m_autoConnectServerRow, srvRl) = makeSettingRow(startupCard,
                                                                     tr("Server"),
                                                                     tr("Choose which server to connect to "
                                                                        "on startup."));
            srvRl->setContentsMargins(SERVER_ROW_LEFT_MARGIN, SUB_ROW_TOP_MARGIN,
                                      SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN);
            m_autoConnectServerButton = new QPushButton(m_autoConnectServerRow);
            m_autoConnectServerButton->setObjectName(QStringLiteral("accentButton"));
            m_autoConnectServerButton->setCursor(Qt::PointingHandCursor);
            m_autoConnectServerButton->setIconSize(QSize(SERVER_FLAG_WIDTH + SERVER_FLAG_GAP, SERVER_FLAG_HEIGHT));
            updateAutoConnectServerButton();
            connect(m_autoConnectServerButton, &QPushButton::clicked, this, [this]()
            {
                StartupServerDialog dialog(m_manager, AppConfig::instance().autoConnectServer(), window());
                if (dialog.exec() != QDialog::Accepted) return;
                AppConfig::instance().setAutoConnectServer(dialog.serverKey());
                updateAutoConnectServerButton();
            });
            // Show/hide when auto-connect toggle changes.
            connect(m_autoConnectToggle, &ToggleWithStatus::toggled, this, [this](bool)
            {
                updateAutoConnectServerRow();
            });
            srvRl->addWidget(m_autoConnectServerButton);
            fitRow(srvRl, m_autoConnectServerButton);
            startupLayout->addWidget(m_autoConnectServerRow); // direct add – no divider above it
            addQuickSetting({.id = QuickSettingIds::AUTO_CONNECT_SERVER, .label = tr("Auto-connect Server"),
                             .section = Section::App, .kind = Kind::Button, .row = m_autoConnectServerRow,
                             .control = m_autoConnectServerButton, .plusOnly = true});
            updateAutoConnectServerRow();
        }

        // Start Hidden
        {
            auto [row, rl] = makeSettingRow(startupCard,
                                            tr("Start Hidden"),
                                            tr("Launch the app in the background without opening a "
                                               "window. Access it anytime via the system tray icon."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().startHidden(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setStartHidden(on);
            });
            rl->addWidget(toggle);
            addStartup(row);
            addQuickSetting({.id = QuickSettingIds::START_HIDDEN, .label = tr("Start Hidden"),
                             .section = Section::App, .row = row, .control = toggle});
        }

        // Measure Latency at Startup
        {
            auto [row, rl] = makeSettingRow(startupCard,
                                            tr("Measure Latency at Startup"),
                                            tr("Measure how quickly every server answers each time the app "
                                               "starts. It needs the VPN off, so auto-connect waits for it, and "
                                               "a VPN that is already connected is disconnected for a few "
                                               "seconds and then connected again."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().measureLatencyAtStartup(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setMeasureLatencyAtStartup(on);
            });
            rl->addWidget(toggle);
            addStartup(row);
            addQuickSetting({.id = QuickSettingIds::MEASURE_LATENCY_AT_STARTUP,
                             .label = tr("Measure Latency at Startup"), .section = Section::App, .row = row,
                             .control = toggle});
        }

        //  Section: Desktop (the window and notifications)
        addHeader(tr("Desktop"));
        auto [windowCard, windowLayout] = makeAppCard();

        {
            auto [row, rl] = makeSettingRow(windowCard,
                                            tr("Close to Tray"),
                                            tr("Closing the window keeps ProtonVPN running in the "
                                               "system tray. Turn this off to quit the app when the "
                                               "window is closed."));
            ToggleWithStatus* closeToTrayToggle = new ToggleWithStatus(row);
            closeToTrayToggle->setOn(AppConfig::instance().closeToTray(), false);
            connect(closeToTrayToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setCloseToTray(on);
            });
            rl->addWidget(closeToTrayToggle);

            // With no system tray there is nowhere to close to, so the window
            // always quits and the choice would be a lie.
            if (QSystemTrayIcon::isSystemTrayAvailable() == false)
            {
                row->setEnabled(false);
                row->setToolTip(tr("Your desktop does not provide a system tray, so closing "
                                   "the window always quits the app."));
            }

            windowLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::CLOSE_TO_TRAY, .label = tr("Close to Tray"),
                             .section = Section::App, .row = row, .control = closeToTrayToggle});
        }

        {
            addDivider(windowLayout, windowCard);
            auto [row, rl] = makeSettingRow(windowCard,
                                            tr("Desktop Notifications"),
                                            tr("Show a system notification when the VPN is connecting, "
                                               "connected, disconnecting, or disconnected."));
            m_notificationsToggle = new ToggleWithStatus(row);
            m_notificationsToggle->setOn(AppConfig::instance().notifications(), false);
            connect(m_notificationsToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setNotifications(on);
            });
            rl->addWidget(m_notificationsToggle);
            windowLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::NOTIFICATIONS, .label = tr("Desktop Notifications"),
                             .section = Section::App, .row = row, .control = m_notificationsToggle});
        }

        //  Plus-only: History and Favorites, folded away for a free account
        QVBoxLayout* appPlusSectionLayout = nullptr;
        std::tie(m_appPlusDivider, m_appPlusSection, appPlusSectionLayout) =
            addPlusSection(appContent, appContentLayout);

        //  Sub-section: Connection History
        addSectionHeader(m_appPlusSection, appPlusSectionLayout, tr("Connection History"));
        auto [histCard, histLayout] = addSectionCard(m_appPlusSection, appPlusSectionLayout);

        bool histFirst = true;
        auto addHist = [&](QWidget* w)
        {
            if (histFirst == false)
            {
                addDivider(histLayout, histCard);
            }
            histFirst = false;
            histLayout->addWidget(w);
        };

        {
            auto [row, rl] = makeSettingRow(histCard,
                                            tr("Recent Connections"),
                                            tr("Number of recent VPN connections to remember and show "
                                               "on the home screen. Set to 0 to disable."));
            m_recentConnectionsSpinBox = new NumberSpinner(row);
            m_recentConnectionsSpinBox->setRange(0, RECENT_CONNECTIONS_MAX);
            m_recentConnectionsSpinBox->setValue(AppConfig::instance().recentConnectionsCount());
            connect(m_recentConnectionsSpinBox, &NumberSpinner::valueChanged, this, [](const int val)
            {
                AppConfig::instance().setRecentConnectionsCount(val);
                ConnectionHistory::instance().trimToCount(val);
            });
            rl->addWidget(m_recentConnectionsSpinBox);
            addHist(row);
            addQuickSetting({.id = QuickSettingIds::RECENT_CONNECTIONS, .label = tr("Recent Connections"),
                             .section = Section::App, .kind = Kind::Number, .row = row,
                             .control = m_recentConnectionsSpinBox, .plusOnly = true});
        }

        // Clear Recent Connections
        {
            m_clearRecentRow = new QWidget(histCard);
            QVBoxLayout* cLayout = new QVBoxLayout(m_clearRecentRow);
            cLayout->setContentsMargins(0, 0, 0, 0);
            cLayout->setSpacing(0);
            QFrame* div = new QFrame(m_clearRecentRow);
            div->setFrameShape(QFrame::HLine);
            div->setObjectName(QStringLiteral("divider"));
            cLayout->addWidget(div);
            auto [inner, rl] = makeSettingRow(m_clearRecentRow,
                                              tr("Clear Recent Connections"),
                                              tr("Remove all saved recent connection history."));
            QPushButton* clearBtn = new QPushButton(tr("Clear"), inner);
            clearBtn->setObjectName(QStringLiteral("dangerButton"));
            clearBtn->setCursor(Qt::PointingHandCursor);
            connect(clearBtn, &QPushButton::clicked, this, [this]()
            {
                ConnectionHistory::instance().clear();
                m_clearRecentRow->setVisible(false);
                emit recentConnectionsCleared();
                ToastNotification::popup(this, tr("Recent connection history cleared."));
            });
            rl->addWidget(clearBtn);
            fitRow(rl, clearBtn);
            cLayout->addWidget(inner);
            histLayout->addWidget(m_clearRecentRow);
            addQuickSetting({.id = QuickSettingIds::CLEAR_RECENT_CONNECTIONS, .label = tr("Clear Recent Connections"),
                             .section = Section::App, .kind = Kind::Button, .row = m_clearRecentRow,
                             .control = clearBtn, .plusOnly = true});
            m_clearRecentRow->setVisible(ConnectionHistory::instance().hasAnyEntries());
            connect(&ConnectionHistory::instance(), &ConnectionHistory::changed, this, [this]()
            {
                m_clearRecentRow->setVisible(ConnectionHistory::instance().hasAnyEntries());
            });
        }

        //  Sub-section: Favorites
        addSectionHeader(m_appPlusSection, appPlusSectionLayout, tr("Favorites"));
        auto [favCard, favLayout] = addSectionCard(m_appPlusSection, appPlusSectionLayout);

        bool favFirst = true;
        auto addFav = [&](QWidget* w)
        {
            if (favFirst == false)
            {
                addDivider(favLayout, favCard);
            }
            favFirst = false;
            favLayout->addWidget(w);
        };

        // Enable Favorites
        {
            auto [row, rl] = makeSettingRow(favCard,
                                            tr("Enable Favorites"),
                                            tr("Allow marking VPN locations as favorites for quick access."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().favoritesEnabled(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setFavoritesEnabled(on);
                emit favoritesEnabledChanged(on);
                if (m_showFavoritesDropdownToggle != nullptr)
                {
                    m_showFavoritesDropdownToggle->setEnabled(on);
                    const QString tip = on == true ? QString()
                                                   : tr("Enable the Favorites system to use this setting.");
                    m_showFavoritesDropdownRow->setToolTip(tip);
                    m_showFavoritesDropdownToggle->setToolTip(tip);
                }
            });
            rl->addWidget(toggle);
            addFav(row);
            addQuickSetting({.id = QuickSettingIds::ENABLE_FAVORITES, .label = tr("Enable Favorites"),
                             .section = Section::App, .row = row, .control = toggle, .plusOnly = true});
        }

        // Clear Favorites
        {
            m_clearFavoritesRow = new QWidget(favCard);
            QVBoxLayout* cLayout = new QVBoxLayout(m_clearFavoritesRow);
            cLayout->setContentsMargins(0, 0, 0, 0);
            cLayout->setSpacing(0);
            QFrame* div = new QFrame(m_clearFavoritesRow);
            div->setFrameShape(QFrame::HLine);
            div->setObjectName(QStringLiteral("divider"));
            cLayout->addWidget(div);
            auto [inner, rl] = makeSettingRow(m_clearFavoritesRow,
                                              tr("Clear Favorites"),
                                              tr("Remove all saved favorite locations."));
            QPushButton* clearBtn = new QPushButton(tr("Clear"), inner);
            clearBtn->setObjectName(QStringLiteral("dangerButton"));
            clearBtn->setCursor(Qt::PointingHandCursor);
            connect(clearBtn, &QPushButton::clicked, this, [this]()
            {
                FavoritesManager::instance().clear();
                m_clearFavoritesRow->setVisible(false);
                emit favoritesCleared();
                ToastNotification::popup(this, tr("Favorites cleared."));
            });
            rl->addWidget(clearBtn);
            fitRow(rl, clearBtn);
            cLayout->addWidget(inner);
            favLayout->addWidget(m_clearFavoritesRow);
            addQuickSetting({.id = QuickSettingIds::CLEAR_FAVORITES, .label = tr("Clear Favorites"),
                             .section = Section::App, .kind = Kind::Button, .row = m_clearFavoritesRow,
                             .control = clearBtn, .plusOnly = true});
            m_clearFavoritesRow->setVisible(FavoritesManager::instance().hasAnyEntries());
            connect(&FavoritesManager::instance(), &FavoritesManager::changed, this, [this]()
            {
                m_clearFavoritesRow->setVisible(FavoritesManager::instance().hasAnyEntries());
            });
        }

        //  Section: About, with the update check
        addHeader(tr("About"));
        auto [aboutCard, aboutLayout] = makeAppCard();
        addAboutRow(aboutCard, aboutLayout);

        {
            addDivider(aboutLayout, aboutCard);
            auto [row, rl] = makeSettingRow(aboutCard,
                                            tr("Check for Updates on Startup"),
                                            tr("Automatically check for a newer version of the app "
                                               "each time it starts."));
            ToggleWithStatus* updateToggle = new ToggleWithStatus(row);
            updateToggle->setOn(AppConfig::instance().checkForUpdates(), false);
            connect(updateToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setCheckForUpdates(on);
            });
            rl->addWidget(updateToggle);
            aboutLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::CHECK_FOR_UPDATES, .label = tr("Check for Updates"),
                             .section = Section::App, .row = row, .control = updateToggle});
        }

        //  Section: Advanced (collapsed until opened)
        CollapsibleSection* advanced = addAdvancedSection(appContent, appContentLayout,
                                                          tr("Background status checks, server measurements "
                                                             "and logging"));
        QWidget* advancedContent = advanced->content();
        QVBoxLayout* advancedLayout = advanced->contentLayout();

        //  Advanced > Connection Status
        addSectionHeader(advancedContent, advancedLayout, tr("Connection Status"));
        auto [statusCard, statusLayout] = addSectionCard(advancedContent, advancedLayout);

        {
            auto [row, rl] = makeSettingRow(statusCard,
                                            tr("Background Status Checks"),
                                            tr("How often the app checks in the background that the VPN is "
                                               "still connected. Checking more often notices a dropped "
                                               "connection sooner, but uses more CPU. With <b>Off</b>, the "
                                               "status shown can be out of date until you open the window. "
                                               "The app always checks when you connect, disconnect, or open "
                                               "its window."));
            StyledComboBox* statusCombo = new StyledComboBox(row);
            // In the order of STATUS_CHECK_CHOICES.
            statusCombo->addItem(tr("Most accurate (15 s)"));
            statusCombo->addItem(tr("Balanced (30 s)"));
            statusCombo->addItem(tr("Light (60 s)"));
            statusCombo->addItem(tr("Off"));
            statusCombo->setCurrentIndex(static_cast<int>(
                std::ranges::find(STATUS_CHECK_CHOICES, AppConfig::instance().statusCheck())
                - std::begin(STATUS_CHECK_CHOICES)));
            connect(statusCombo, &QComboBox::currentIndexChanged, this, [this](const int idx)
            {
                if (idx < 0 || idx >= static_cast<int>(std::size(STATUS_CHECK_CHOICES))) return;
                AppConfig::instance().setStatusCheck(STATUS_CHECK_CHOICES[idx]);
                emit statusCheckChanged();
            });
            rl->addWidget(statusCombo);
            fitRow(rl, statusCombo);
            statusLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::STATUS_CHECK, .label = tr("Background Status Checks"),
                             .section = Section::App, .kind = Kind::Combo, .row = row,
                             .control = statusCombo});
        }

        //  Advanced > Server Measurements
        addSectionHeader(advancedContent, advancedLayout, tr("Server Measurements"));
        auto [measureCard, measureLayout] = addSectionCard(advancedContent, advancedLayout);

        {
            auto [row, rl] = makeSettingRow(measureCard,
                                            tr("Latency Measurement"),
                                            tr("How many servers a latency measurement contacts at once. "
                                               "<b>Fast</b> finishes soonest; <b>Thorough</b> takes longer, "
                                               "but a busy network or router throws it off less."));
            StyledComboBox* speedCombo = new StyledComboBox(row);
            // In the order of MEASUREMENT_SPEED_CHOICES.
            speedCombo->addItem(tr("Fast"));
            speedCombo->addItem(tr("Balanced"));
            speedCombo->addItem(tr("Thorough"));
            speedCombo->setCurrentIndex(static_cast<int>(
                std::ranges::find(MEASUREMENT_SPEED_CHOICES, AppConfig::instance().measurementSpeed())
                - std::begin(MEASUREMENT_SPEED_CHOICES)));
            connect(speedCombo, &QComboBox::currentIndexChanged, this, [](const int idx)
            {
                if (idx < 0 || idx >= static_cast<int>(std::size(MEASUREMENT_SPEED_CHOICES))) return;
                AppConfig::instance().setMeasurementSpeed(MEASUREMENT_SPEED_CHOICES[idx]);
            });
            rl->addWidget(speedCombo);
            fitRow(rl, speedCombo);
            measureLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::MEASUREMENT_SPEED, .label = tr("Latency Measurement"),
                             .section = Section::App, .kind = Kind::Combo, .row = row, .control = speedCombo});
        }

        {
            addDivider(measureLayout, measureCard);
            auto [row, rl] = makeSettingRow(measureCard,
                                            tr("Forget Old Measurements"),
                                            tr("Remove latency and download speed results more than 24 hours "
                                               "old. Servers get busier and quieter through the day, so older "
                                               "results can mislead."));
            ToggleWithStatus* forgetToggle = new ToggleWithStatus(row);
            forgetToggle->setOn(AppConfig::instance().forgetOldMeasurements(), false);
            connect(forgetToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setForgetOldMeasurements(on);
                RatingStore::instance().setForgetOld(on);
            });
            rl->addWidget(forgetToggle);
            measureLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::FORGET_OLD_MEASUREMENTS, .label = tr("Forget Old Measurements"),
                             .section = Section::App, .row = row, .control = forgetToggle});
        }

        // Clear Measurements, while there are any
        {
            QWidget* clearRow = new QWidget(measureCard);
            QVBoxLayout* cLayout = new QVBoxLayout(clearRow);
            cLayout->setContentsMargins(0, 0, 0, 0);
            cLayout->setSpacing(0);
            QFrame* div = new QFrame(clearRow);
            div->setFrameShape(QFrame::HLine);
            div->setObjectName(QStringLiteral("divider"));
            cLayout->addWidget(div);
            auto [inner, rl] = makeSettingRow(clearRow,
                                              tr("Clear Measurements"),
                                              tr("Remove every latency and download speed result."));
            QPushButton* clearBtn = new QPushButton(tr("Clear"), inner);
            clearBtn->setObjectName(QStringLiteral("dangerButton"));
            clearBtn->setCursor(Qt::PointingHandCursor);
            connect(clearBtn, &QPushButton::clicked, this, [this]()
            {
                RatingStore::instance().clear();
                ToastNotification::popup(this, tr("Measurements cleared."));
            });
            rl->addWidget(clearBtn);
            fitRow(rl, clearBtn);
            cLayout->addWidget(inner);
            measureLayout->addWidget(clearRow);
            addQuickSetting({.id = QuickSettingIds::CLEAR_MEASUREMENTS, .label = tr("Clear Measurements"),
                             .section = Section::App, .kind = Kind::Button, .row = clearRow, .control = clearBtn});
            clearRow->setVisible(RatingStore::instance().isEmpty() == false);
            connect(&RatingStore::instance(), &RatingStore::changed, clearRow, [clearRow]()
            {
                clearRow->setVisible(RatingStore::instance().isEmpty() == false);
            });
        }

        //  Advanced > Logging
        addSectionHeader(advancedContent, advancedLayout, tr("Logging"));
        auto [loggingCard, loggingLayout] = addSectionCard(advancedContent, advancedLayout);

        {
            auto [row, rl] = makeSettingRow(loggingCard,
                                            tr("Write Logs to File"),
                                            tr("Save diagnostic logs to disk for troubleshooting. "
                                               "The %1 most recent log files are kept.")
                                                .arg(FileLogger::MAX_ROTATED_LOGS));
            ToggleWithStatus* logToFileToggle = new ToggleWithStatus(row);
            logToFileToggle->setOn(AppConfig::instance().logToFile(), false);
            connect(logToFileToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setLogToFile(on);
            });
            rl->addWidget(logToFileToggle);
            loggingLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::LOG_TO_FILE, .label = tr("Write Logs to File"),
                             .section = Section::App, .row = row, .control = logToFileToggle});
        }

        {
            addDivider(loggingLayout, loggingCard);
            auto [row, rl] = makeSettingRow(loggingCard,
                                            tr("Verbose Logging"),
                                            tr("Print extra detail to the log, such as every server and "
                                               "node a location's Properties lists. Launching with "
                                               "<code>--verbose</code> turns it on for one run."));
            ToggleWithStatus* verboseToggle = new ToggleWithStatus(row);
            verboseToggle->setOn(AppConfig::instance().verboseLogging(), false);
            connect(verboseToggle, &ToggleWithStatus::toggled, this, [](const bool on)
            {
                AppConfig::instance().setVerboseLogging(on);
            });
            rl->addWidget(verboseToggle);
            loggingLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::VERBOSE_LOGGING, .label = tr("Verbose Logging"),
                             .section = Section::App, .row = row, .control = verboseToggle});
        }

        appContentLayout->addStretch();
    }
}

// Appearance section: theme, the VPN page's globe, and which pickers it shows.
void SettingsPage::buildAppearanceSection()
{
    {
        using Section = QuickSettingSource::Section;
        using Kind = QuickSettingSource::Kind;
        auto [appearanceContent, appearanceContentLayout] =
            addSection(tr("Appearance"), QStringLiteral(":/assets/eye-show.svg"));

        //  Section: Theme
        addSectionHeader(appearanceContent, appearanceContentLayout, tr("Theme"));
        auto [themeCard, themeLayout] = addSectionCard(appearanceContent, appearanceContentLayout);
        addThemeRow(themeCard, themeLayout);

        //  Section: Globe
        addSectionHeader(appearanceContent, appearanceContentLayout, tr("Globe"));
        auto [globeCard, globeLayout] = addSectionCard(appearanceContent, appearanceContentLayout);

        //  Globe Animation
        {
            auto [row, rl] = makeSettingRow(globeCard, tr("Animation"), globeDescription());
            QLabel* descLabel = row->findChild<QLabel*>(QStringLiteral("settingsDesc"));
            m_globeCombo = new GlobeAnimationCombo(row);
            connect(m_globeCombo, &GlobeAnimationCombo::changed, this, [this]()
            {
                updateGlobePauseToggle();
                emit globeSettingsChanged();
            });
            // Auto is described only once the desktop's preference turns out
            // to be readable, which is when the combo box starts listing it.
            connect(&MotionPreference::instance(), &MotionPreference::changed, descLabel, [descLabel]()
            {
                descLabel->setText(globeDescription());
            });

            rl->addWidget(m_globeCombo);
            fitRow(rl, m_globeCombo);
            globeLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::GLOBE_ANIMATION, .label = tr("Globe Animation"),
                             .section = Section::Appearance, .kind = Kind::Combo, .row = row,
                             .control = m_globeCombo});
        }

        //  Pause Globe When Unfocused
        {
            addDivider(globeLayout, globeCard);
            auto [row, rl] = makeSettingRow(globeCard,
                                            tr("Pause When Unfocused"),
                                            tr("Stop the globe from spinning while another window has focus, "
                                               "to save CPU."));
            m_globePauseToggle = new ToggleWithStatus(row);
            m_globePauseToggle->setOn(AppConfig::instance().globePauseWhenUnfocused(), false);
            updateGlobePauseToggle();
            connect(m_globePauseToggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setGlobePauseWhenUnfocused(on);
                emit globeSettingsChanged();
            });
            rl->addWidget(m_globePauseToggle);
            globeLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::GLOBE_PAUSE, .label = tr("Pause Globe When Unfocused"),
                             .section = Section::Appearance, .row = row, .control = m_globePauseToggle});
        }

        //  Section: Main Page
        addSectionHeader(appearanceContent, appearanceContentLayout, tr("Main Page"));
        auto [mainPageCard, mainPageLayout] = addSectionCard(appearanceContent, appearanceContentLayout);

        //  Show Countries
        {
            auto [row, rl] = makeSettingRow(mainPageCard,
                                            tr("Show Countries"),
                                            tr("Show the Countries list beside the main VPN page when the "
                                               "window is wide enough."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().showCountriesSidebar(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setShowCountriesSidebar(on);
                emit countriesSidebarVisibilityChanged(on);
            });
            rl->addWidget(toggle);
            mainPageLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::SHOW_COUNTRIES, .label = tr("Show Countries"),
                             .section = Section::Appearance, .row = row, .control = toggle});
        }

        //  Show Quick Settings
        {
            addDivider(mainPageLayout, mainPageCard);
            auto [row, rl] = makeSettingRow(mainPageCard,
                                            tr("Show Quick Settings"),
                                            tr("Show quick settings beside the main VPN page when the window "
                                               "is wide enough. Right-click any setting to add it to them or "
                                               "take it out, up to %1.").arg(AppConfig::QUICK_SETTINGS_MAX));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().showQuickSettings(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setShowQuickSettings(on);
                emit quickSettingsChanged();
            });
            rl->addWidget(toggle);
            mainPageLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::SHOW_QUICK_SETTINGS, .label = tr("Show Quick Settings"),
                             .section = Section::Appearance, .row = row, .control = toggle});
        }

        //  Restore Default Quick Settings
        {
            addDivider(mainPageLayout, mainPageCard);
            auto [row, rl] = makeSettingRow(mainPageCard,
                                            tr("Default Quick Settings"),
                                            tr("Put back the quick settings the app starts with."));
            QPushButton* restoreBtn = new QPushButton(tr("Restore"), row);
            restoreBtn->setObjectName(QStringLiteral("accentButton"));
            restoreBtn->setCursor(Qt::PointingHandCursor);
            connect(restoreBtn, &QPushButton::clicked, this, [this]()
            {
                AppConfig::instance().setQuickSettings(AppConfig::defaultQuickSettings());
                emit quickSettingsChanged();
                ToastNotification::popup(this, tr("Quick settings restored to their defaults."));
            });
            rl->addWidget(restoreBtn);
            fitRow(rl, restoreBtn);
            mainPageLayout->addWidget(row);
        }

        //  Plus-only: a free account has no dropdowns to show
        QVBoxLayout* appearancePlusLayout = nullptr;
        std::tie(m_appearancePlusDivider, m_appearancePlusSection, appearancePlusLayout) =
            addPlusSection(appearanceContent, appearanceContentLayout);

        //  Section: Main Page Dropdowns
        addSectionHeader(m_appearancePlusSection, appearancePlusLayout, tr("Main Page Dropdowns"));
        auto [dropdownCard, dropdownLayout] = addSectionCard(m_appearancePlusSection, appearancePlusLayout);

        //  Show Selected Location Picker
        {
            auto [row, rl] = makeSettingRow(dropdownCard,
                                            tr("Show Selected Location"),
                                            tr("Display the Selected Location dropdown on the main VPN page."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().showLocationPicker(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setShowLocationPicker(on);
                emit locationPickerVisibilityChanged(on);
            });
            rl->addWidget(toggle);
            dropdownLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::SHOW_LOCATION_PICKER, .label = tr("Show Selected Location"),
                             .section = Section::Appearance, .row = row, .control = toggle, .plusOnly = true});
        }

        //  Show Favorites Dropdown
        {
            addDivider(dropdownLayout, dropdownCard);
            auto [row, rl] = makeSettingRow(dropdownCard,
                                            tr("Show Favorites Dropdown"),
                                            tr("Display the Favorites dropdown on the main VPN page."));
            ToggleWithStatus* toggle = new ToggleWithStatus(row);
            toggle->setOn(AppConfig::instance().showFavoritesDropdown(), false);
            connect(toggle, &ToggleWithStatus::toggled, this, [this](const bool on)
            {
                AppConfig::instance().setShowFavoritesDropdown(on);
                emit favoritesDropdownVisibilityChanged(on);
            });
            rl->addWidget(toggle);

            m_showFavoritesDropdownRow    = row;
            m_showFavoritesDropdownToggle = toggle;

            if (AppConfig::instance().favoritesEnabled() == false)
            {
                const QString tip = tr("Enable the Favorites system to use this setting.");
                toggle->setEnabled(false);
                row->setToolTip(tip);
                toggle->setToolTip(tip);
            }

            dropdownLayout->addWidget(row);
            addQuickSetting({.id = QuickSettingIds::SHOW_FAVORITES_DROPDOWN, .label = tr("Show Favorites Dropdown"),
                             .section = Section::Appearance, .row = row, .control = toggle, .plusOnly = true});
        }

        appearanceContentLayout->addStretch();
    }
}

void SettingsPage::updateGlobePauseToggle() const
{
    // Nothing to pause with the globe off.
    m_globePauseToggle->setEnabled(AppConfig::instance().globeAnimation() != AppConfig::GlobeAnimation::Off);
}

// static
QString SettingsPage::globeDescription()
{
    if (MotionPreference::instance().support() == MotionPreference::Support::Available)
    {
        return tr("Show a slowly spinning globe behind the connect button that turns to face the "
                  "country you connect to. Auto follows your desktop's reduce-motion setting. "
                  "Off removes it.");
    }
    return tr("Show a slowly spinning globe behind the connect button that turns to face the "
              "country you connect to. Off removes it.");
}

// The theme: a tile for each, with a small picture of it. The combo box the
// tiles set stays hidden: it is what applies the theme, and what the quick
// settings copy as they do any other setting.
void SettingsPage::addThemeRow(QWidget* card, QVBoxLayout* cardLayout)
{
    using Section = QuickSettingSource::Section;
    using Kind = QuickSettingSource::Kind;
    QWidget* row = new QWidget(card);
    QVBoxLayout* rowLayout = new QVBoxLayout(row);
    rowLayout->setContentsMargins(SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN, SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN);
    rowLayout->setSpacing(THEME_ROW_SPACING);
    QLabel* desc = new QLabel(tr("Choose the color scheme for the app. System follows your desktop's choice of "
                                 "light or dark."), row);
    desc->setObjectName(QStringLiteral("settingsDesc"));
    desc->setWordWrap(true);
    rowLayout->addWidget(desc);

    m_themeCombo = new StyledComboBox(row);
    // In the order of the THEME_IDX_* constants.
    m_themeCombo->addItem(tr("System Settings"));
    m_themeCombo->addItem(tr("Dark"));
    m_themeCombo->addItem(tr("Light"));
    m_themeCombo->hide();

    struct Tile
    {
        ThemePreview::Look look;
        int index;
        QString name;
    };
    const Tile tiles[] = {
        {.look = ThemePreview::Look::System, .index = THEME_IDX_SYSTEM, .name = tr("System")},
        {.look = ThemePreview::Look::Dark, .index = THEME_IDX_DARK, .name = tr("Dark")},
        {.look = ThemePreview::Look::Light, .index = THEME_IDX_LIGHT, .name = tr("Light")},
    };
    QHBoxLayout* tileRow = new QHBoxLayout();
    tileRow->setSpacing(THEME_TILE_SPACING);
    m_themeTiles = new QButtonGroup(this);
    m_themeTiles->setExclusive(true);
    for (const Tile& tile : tiles)
    {
        QPushButton* button = new QPushButton(row);
        button->setObjectName(QStringLiteral("themeTile"));
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setAccessibleName(tile.name);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        button->setMinimumWidth(THEME_TILE_MIN_WIDTH);
        button->setMaximumWidth(THEME_TILE_MAX_WIDTH);
        QVBoxLayout* tileLayout = new QVBoxLayout(button);
        tileLayout->setContentsMargins(THEME_TILE_PADDING, THEME_TILE_PADDING, THEME_TILE_PADDING, THEME_TILE_PADDING);
        tileLayout->setSpacing(THEME_TILE_PADDING);
        tileLayout->addWidget(new ThemePreview(tile.look, button));
        QLabel* name = new QLabel(tile.name, button);
        name->setObjectName(QStringLiteral("themeTileLabel"));
        name->setAlignment(Qt::AlignCenter);
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        tileLayout->addWidget(name);
        // A button sizes itself to its own text, of which it has none.
        button->setMinimumHeight(tileLayout->sizeHint().height());
        connect(button, &QAbstractButton::toggled, name, [name](const bool checked)
        {
            setStyleProperty(name, "selected", checked);
        });
        m_themeTiles->addButton(button, tile.index);
        tileRow->addWidget(button, 1);
    }
    tileRow->addStretch();
    rowLayout->addLayout(tileRow);

    {
        const AppConfig::Theme t = AppConfig::instance().theme();
        const int idx = (t == AppConfig::Theme::Dark)  ? THEME_IDX_DARK  :
                        (t == AppConfig::Theme::Light) ? THEME_IDX_LIGHT : THEME_IDX_SYSTEM;
        m_themeCombo->setCurrentIndex(idx);
        m_themeTiles->button(idx)->setChecked(true);
    }

    connect(m_themeTiles, &QButtonGroup::idClicked, m_themeCombo, &QComboBox::setCurrentIndex);
    connect(m_themeCombo, &QComboBox::currentIndexChanged, this, [this](const int idx)
    {
        QAbstractButton* tile = m_themeTiles->button(idx);
        if (tile != nullptr)
        {
            tile->setChecked(true);
        }
        const AppConfig::Theme t = (idx == THEME_IDX_DARK)  ? AppConfig::Theme::Dark  :
                                   (idx == THEME_IDX_LIGHT) ? AppConfig::Theme::Light :
                                                               AppConfig::Theme::System;
        AppConfig::instance().setTheme(t);
        ThemeManager::apply(t);
    });

    cardLayout->addWidget(row);
    addQuickSetting({.id = QuickSettingIds::THEME, .label = tr("Theme"), .section = Section::Appearance,
                     .kind = Kind::Combo, .row = row, .control = m_themeCombo});
}

// The app's logo, name and version, and the button that opens About.
void SettingsPage::addAboutRow(QWidget* card, QVBoxLayout* cardLayout)
{
    auto [row, rowLayout] = makeSettingRow(card, QString(), QString());
    // In place of the usual name and description.
    QLayoutItem* textItem = rowLayout->takeAt(0);
    delete textItem->widget();
    delete textItem;

    QHBoxLayout* identity = new QHBoxLayout();
    identity->setSpacing(ABOUT_SPACING);
    QLabel* logo = new QLabel(row);
    logo->setPixmap(GeoUtils::svgPixmap(QStringLiteral(":/assets/proton-vpn-sign.svg"), ABOUT_LOGO_SIZE));
    identity->addWidget(logo, 0, Qt::AlignVCenter);
    QVBoxLayout* nameColumn = new QVBoxLayout();
    nameColumn->setSpacing(ABOUT_NAME_SPACING);
    QLabel* name = new QLabel(tr("ProtonVPN Qt App"), row);
    name->setObjectName(QStringLiteral("aboutName"));
    nameColumn->addWidget(name);
    const AppVersion::Info& version = AppVersion::embedded();
    const QString tagline = version.appVersion.isEmpty() == true
        ? tr("An unofficial front-end for the Proton VPN CLI")
        : tr("Version %1 · An unofficial front-end for the Proton VPN CLI").arg(version.fullVersion());
    QLabel* details = new QLabel(tagline, row);
    details->setObjectName(QStringLiteral("settingsDesc"));
    details->setWordWrap(true);
    nameColumn->addWidget(details);
    identity->addLayout(nameColumn, 1);
    rowLayout->addLayout(identity, 1);

    QPushButton* aboutBtn = new QPushButton(tr("About"), row);
    aboutBtn->setObjectName(QStringLiteral("secondaryButton"));
    aboutBtn->setCursor(Qt::PointingHandCursor);
    aboutBtn->setToolTip(tr("Versions, licenses and credits"));
    connect(aboutBtn, &QPushButton::clicked, this, [this]()
    {
        AboutDialog dialog(m_installedCliVersion, this);
        dialog.exec();
    });
    rowLayout->addWidget(aboutBtn);
    fitRow(rowLayout, aboutBtn);
    cardLayout->addWidget(row);
}

// static
QString SettingsPage::cliNote()
{
    return tr("These are the Proton VPN CLI's own settings: the app reads and changes them through the CLI, so "
              "they also apply when you use it directly.");
}

// VPN section: everything applied through `protonvpn config set`.
void SettingsPage::buildVpnSection()
{
    auto [vpnColumn, vpnColumnLayout] = addSection(tr("VPN"), QStringLiteral(":/assets/power.svg"));

    //  Where these settings live, and the button that reads them again. The
    //  note also shows the progress while they are read (see setLoading()).
    {
        QHBoxLayout* noteRow = new QHBoxLayout();
        noteRow->setSpacing(NOTE_SPACING);
        m_statusLabel = new QLabel(cliNote(), vpnColumn);
        m_statusLabel->setObjectName(QStringLiteral("settingsDesc"));
        m_statusLabel->setWordWrap(true);
        noteRow->addWidget(m_statusLabel, 1);
        m_refreshBtn = new QToolButton(vpnColumn);
        m_refreshBtn->setObjectName(QStringLiteral("refreshButton"));
        m_refreshBtn->setText(QStringLiteral("↻"));
        m_refreshBtn->setToolTip(tr("Read the settings from the CLI again"));
        m_refreshBtn->setFixedSize(HEADER_BUTTON_SIZE, HEADER_BUTTON_SIZE);
        m_refreshBtn->setCursor(Qt::PointingHandCursor);
        connect(m_refreshBtn, &QToolButton::clicked, this, &SettingsPage::refresh);
        noteRow->addWidget(m_refreshBtn, 0, Qt::AlignTop);
        vpnColumnLayout->addLayout(noteRow);
    }

    // Everything else, disabled while the VPN connects or disconnects.
    m_vpnCard = new QWidget(vpnColumn);
    QVBoxLayout* vpnLayout = new QVBoxLayout(m_vpnCard);
    vpnLayout->setContentsMargins(0, SECTION_GAP, 0, 0);
    vpnLayout->setSpacing(SECTION_SPACING);
    vpnColumnLayout->addWidget(m_vpnCard);
    vpnColumnLayout->addStretch();

    m_cliControls = new CliSettingControls(m_manager, this);
    connect(m_cliControls, &CliSettingControls::reconnectStarted, this, [this]()
    {
        m_sequencePending = true;
    });

    using Section = QuickSettingSource::Section;
    using Kind = QuickSettingSource::Kind;
    // Offers a row made by makeToggleRow() or makeComboRow() to the quick
    // settings, and returns it.
    auto offer = [this](QWidget* row, const QString& id, const QString& label, const Kind kind,
                        const bool plusOnly) -> QWidget*
    {
        QWidget* control = kind == Kind::Combo ? static_cast<QWidget*>(row->findChild<QComboBox*>())
                                               : static_cast<QWidget*>(row->findChild<ToggleWithStatus*>());
        addQuickSetting({.id = id, .label = label, .section = Section::Vpn, .kind = kind, .row = row,
                         .control = control, .plusOnly = plusOnly});
        return row;
    };

    //  Section: Connection
    addSectionHeader(m_vpnCard, vpnLayout, tr("Connection"));
    auto [connectionCard, connectionLayout] = addSectionCard(m_vpnCard, vpnLayout);
    bool vpnFirst = true;
    auto addVpn = [&](QWidget* w)
    {
        if (vpnFirst == false)
        {
            addDivider(connectionLayout, connectionCard);
        }
        vpnFirst = false;
        connectionLayout->addWidget(w);
    };

    //  IPv6
    addVpn(offer(makeToggleRow(connectionCard,
                               tr("IPv6"),
                               tr("Enable IPv6 support over the VPN tunnel."),
                               QStringLiteral("ipv6"),
                               QStringLiteral("on"),
                               /*requiresReconnect=*/true),
                 QuickSettingIds::IPV6, tr("IPv6"), Kind::Toggle, false));

    //  Kill Switch
    {
        QWidget* ksContainer = new QWidget(connectionCard);
        QVBoxLayout* ksVLayout = new QVBoxLayout(ksContainer);
        ksVLayout->setContentsMargins(0, 0, 0, 0);
        ksVLayout->setSpacing(0);

        auto [ksRow, ksRowLayout] = makeSettingRow(ksContainer,
                                                   tr("Kill Switch"),
                                                   tr("Block internet access if the VPN connection drops unexpectedly."));
        m_killSwitchToggle = new ToggleWithStatus(ksRow);
        ksRowLayout->addWidget(m_killSwitchToggle, 0);
        ksVLayout->addWidget(ksRow);

        m_killSwitchSubPanel = new QWidget(ksContainer);
        m_killSwitchSubPanel->setVisible(false);
        QVBoxLayout* spLayout = new QVBoxLayout(m_killSwitchSubPanel);
        spLayout->setContentsMargins(KS_SUBPANEL_H_MARGIN, 0, KS_SUBPANEL_H_MARGIN, KS_SUBPANEL_BOT_MARGIN);
        spLayout->setSpacing(0);

        QFrame* spSep = new QFrame(m_killSwitchSubPanel);
        spSep->setFrameShape(QFrame::HLine);
        spSep->setObjectName(QStringLiteral("divider"));
        spLayout->addWidget(spSep);

        QButtonGroup* radioGroup = new QButtonGroup(m_killSwitchSubPanel);

        auto makeKsOption = [&](const QString& title, const QString& desc,
                                const bool enabled, const bool checked) -> QRadioButton*
        {
            QWidget* optRow = new QWidget(m_killSwitchSubPanel);
            QHBoxLayout* hl = new QHBoxLayout(optRow);
            hl->setContentsMargins(0, KS_OPTION_V_MARGIN, 0, KS_OPTION_V_MARGIN);
            hl->setSpacing(KS_OPTION_H_SPACING);

            QRadioButton* radio = new QRadioButton(optRow);
            radio->setChecked(checked);
            radio->setEnabled(enabled);
            hl->addWidget(radio, 0, Qt::AlignTop);

            QWidget* textCol = new QWidget(optRow);
            QVBoxLayout* vl = new QVBoxLayout(textCol);
            vl->setContentsMargins(0, 0, 0, 0);
            vl->setSpacing(KS_TEXT_COL_SPACING);

            QLabel* titleLbl = new QLabel(title, textCol);
            titleLbl->setObjectName(QStringLiteral("infoKey"));
            titleLbl->setProperty("disabled", enabled == false);
            vl->addWidget(titleLbl);

            QLabel* descLbl = new QLabel(desc, textCol);
            descLbl->setObjectName(QStringLiteral("settingsDesc"));
            descLbl->setWordWrap(true);
            QFont f = descLbl->font();
            f.setPointSize(qMax(f.pointSize() - DESC_FONT_REDUCTION, DESC_FONT_MIN_SIZE));
            descLbl->setFont(f);
            descLbl->setProperty("disabled", enabled == false);
            vl->addWidget(descLbl);

            hl->addWidget(textCol, 1);
            spLayout->addWidget(optRow);
            return radio;
        };

        QRadioButton* standardRadio = makeKsOption(
            tr("Standard"),
            tr("Automatically disconnect from the internet if the VPN connection is lost."),
            true, true);
        radioGroup->addButton(standardRadio);

        QFrame* optSep = new QFrame(m_killSwitchSubPanel);
        optSep->setFrameShape(QFrame::HLine);
        optSep->setObjectName(QStringLiteral("divider"));
        spLayout->addWidget(optSep);

        QRadioButton* advancedRadio = makeKsOption(
            tr("Advanced"),
            tr("Only allow internet access when connected to ProtonVPN. "
               "Advanced kill switch will remain active even when you restart your device."),
            false, false);
        radioGroup->addButton(advancedRadio);
        const QString advTooltip = tr(
            "Temporarily removed from the Proton VPN CLI - not currently available.");
        advancedRadio->setToolTip(advTooltip);
        advancedRadio->parentWidget()->setToolTip(advTooltip);

        ksVLayout->addWidget(m_killSwitchSubPanel);

        connect(m_killSwitchToggle, &ToggleWithStatus::toggled, this, [this](const bool on)
        {
            if (m_manager->currentState() != VpnState::Disconnected)
            {
                m_killSwitchToggle->blockSignals(true);
                m_killSwitchToggle->setOn(on == false, false);
                m_killSwitchToggle->blockSignals(false);
                m_killSwitchSubPanel->setVisible(on == false);

                showReconnectDialog(tr("Kill Switch"), [this, on]()
                {
                    m_killSwitchToggle->blockSignals(true);
                    m_killSwitchToggle->setOn(on, true);
                    m_killSwitchToggle->blockSignals(false);
                    m_killSwitchSubPanel->setVisible(on);
                    m_sequencePending = true;
                    const QString val = on == true ? QStringLiteral("standard")
                                                   : QStringLiteral("off");
                    m_manager->applyConfigValueAndReconnect(
                        QStringLiteral("kill-switch"), val);
                });
                return;
            }

            m_killSwitchSubPanel->setVisible(on);
            m_manager->applyConfigValue(QStringLiteral("kill-switch"),
                                        on == true ? QStringLiteral("standard") : QStringLiteral("off"));
        });

        addVpn(ksContainer);
        addQuickSetting({.id = QuickSettingIds::KILL_SWITCH, .label = tr("Kill Switch"),
                         .section = Section::Vpn, .row = ksRow, .control = m_killSwitchToggle});
    }

    //  Plus-only: NAT type, VPN Accelerator and NetShield
    QVBoxLayout* plusSectionLayout = nullptr;
    std::tie(m_plusDivider, m_plusSection, plusSectionLayout) = addPlusSection(m_vpnCard, vpnLayout);
    addSectionHeader(m_plusSection, plusSectionLayout, tr("Features"));
    auto [plusCard, plusLayout] = addSectionCard(m_plusSection, plusSectionLayout);

    bool plusFirst = true;
    auto addPlus = [&](QWidget* w)
    {
        if (plusFirst == false)
        {
            addDivider(plusLayout, plusCard);
        }
        plusFirst = false;
        plusLayout->addWidget(w);
    };

    //  NAT Type
    addPlus(offer(makeComboRow(plusCard,
                               tr("NAT Type"),
                               tr("Controls how the VPN server maps your connection. "
                                  "<b>Strict (Type 3)</b> is the default and best for privacy. "
                                  "<b>Moderate (Type 2)</b> improves compatibility for online gaming and WebRTC, "
                                  "at a slight privacy trade-off. "
                                  "<a href='https://protonvpn.com/support/moderate-nat'>Read more</a>"),
                               QStringLiteral("moderate-nat"),
                               {tr("Strict (Type 3)"),
                                tr("Moderate (Type 2)")},
                               {QStringLiteral("off"), QStringLiteral("on")},
                               /*requiresReconnect=*/true),
                  QuickSettingIds::NAT_TYPE, tr("NAT Type"), Kind::Combo, true));

    //  VPN Accelerator
    addPlus(offer(makeToggleRow(plusCard,
                                tr("VPN Accelerator"),
                                tr("Boost connection speeds using advanced protocol techniques."),
                                QStringLiteral("vpn-accelerator")),
                  QuickSettingIds::VPN_ACCELERATOR, tr("VPN Accelerator"), Kind::Toggle, true));

    //  NetShield
    addPlus(offer(makeComboRow(plusCard,
                               tr("NetShield Ad-blocker"),
                               tr("Block malware, ads, and trackers at the DNS level."),
                               QStringLiteral("netshield"),
                               {
                                   tr("Off"),
                                   tr("Malware only"),
                                   tr("Malware, ads & trackers")
                               },
                               {
                                   QStringLiteral("off"),
                                   QStringLiteral("malware-only"),
                                   QStringLiteral("malware-ads-trackers")
                               }),
                  QuickSettingIds::NETSHIELD, tr("NetShield"), Kind::Combo, true));

    //  Advanced (collapsed until opened)
    CollapsibleSection* advanced = addAdvancedSection(m_vpnCard, vpnLayout,
                                                      tr("Crash reports, port forwarding and custom DNS"));
    QWidget* advancedContent = advanced->content();
    QVBoxLayout* advancedLayout = advanced->contentLayout();

    //  Anonymous Crash Reports
    addSectionHeader(advancedContent, advancedLayout, tr("Diagnostics"));
    auto [diagnosticsCard, diagnosticsLayout] = addSectionCard(advancedContent, advancedLayout);
    diagnosticsLayout->addWidget(offer(
        makeToggleRow(diagnosticsCard,
                      tr("Anonymous Crash Reports"),
                      tr("Send anonymous crash reports to Proton for the VPN CLI tool - not this Qt app."),
                      QStringLiteral("anonymous-crash-reports")),
        QuickSettingIds::CRASH_REPORTS, tr("Crash Reports"), Kind::Toggle, false));

    //  The advanced settings only Plus members can change
    QVBoxLayout* advancedPlusSectionLayout = nullptr;
    std::tie(m_advancedPlusDivider, m_advancedPlusSection, advancedPlusSectionLayout) =
        addPlusSection(advancedContent, advancedLayout);
    addSectionHeader(m_advancedPlusSection, advancedPlusSectionLayout, tr("Network"));
    auto [networkCard, advancedPlusLayout] = addSectionCard(m_advancedPlusSection, advancedPlusSectionLayout);

    //  Port Forwarding
    {
        QWidget* pfRow = makeToggleRow(networkCard,
                                       tr("Port Forwarding"),
                                       tr("Bypass firewalls to connect to P2P servers and devices in your local network. "
                                          "<a href='https://protonvpn.com/support/port-forwarding'>Learn more</a>"),
                                       QStringLiteral("port-forwarding"));
        m_portForwardingToggle = pfRow->findChild<ToggleWithStatus*>();

        connect(m_portForwardingToggle, &ToggleWithStatus::toggled, this, [this](const bool on)
        {
            if (on == true && NatPmpManager::isInstalled() == false)
            {
                NatpmpcDialog dlg(this);
                dlg.exec();
            }
        });

        connect(m_portForwardingToggle, &ToggleWithStatus::toggled, this, [this](const bool on)
        {
            if (on == false && m_settingsPortRow != nullptr)
            {
                m_settingsPortRow->setVisible(false);
            }
        });

        advancedPlusLayout->addWidget(pfRow);
        addQuickSetting({.id = QuickSettingIds::PORT_FORWARDING, .label = tr("Port Forwarding"),
                         .section = Section::Vpn, .row = pfRow, .control = m_portForwardingToggle,
                         .plusOnly = true});

        m_settingsPortRow = new QWidget(networkCard);
        m_settingsPortRow->setObjectName(QStringLiteral("settingsPortRow"));
        QHBoxLayout* portRowLayout = new QHBoxLayout(m_settingsPortRow);
        portRowLayout->setContentsMargins(PORT_ROW_H_MARGIN, 0, PORT_ROW_H_MARGIN, PORT_ROW_BOT_MARGIN);
        portRowLayout->setSpacing(PORT_ROW_SPACING);

        QLabel* portTitleLabel = new QLabel(tr("Forwarded Port:"), m_settingsPortRow);
        portTitleLabel->setObjectName(QStringLiteral("infoLabel"));
        portRowLayout->addWidget(portTitleLabel, 0, Qt::AlignVCenter);

        QWidget* btnGroup = new QWidget(m_settingsPortRow);
        QHBoxLayout* btnGroupLayout = new QHBoxLayout(btnGroup);
        btnGroupLayout->setContentsMargins(0, 0, 0, 0);
        btnGroupLayout->setSpacing(0);

        m_settingsPortLabel = new QLabel(QStringLiteral("-"), btnGroup);
        m_settingsPortLabel->setObjectName(QStringLiteral("portValueLabel"));
        m_settingsPortLabel->setAlignment(Qt::AlignCenter);
        {
            QFont f = m_settingsPortLabel->font();
            f.setBold(true);
            f.setPointSize(f.pointSize() + PORT_FONT_SIZE_BOOST);
            m_settingsPortLabel->setFont(f);
        }
        btnGroupLayout->addWidget(m_settingsPortLabel);

        QPixmap clipPix(PORT_COPY_ICON_SIZE, PORT_COPY_ICON_SIZE);
        clipPix.fill(Qt::transparent);
        {
            QPainter clipPainter(&clipPix);
            QSvgRenderer clipRenderer(QStringLiteral(":/assets/clipboard2-plus.svg"));
            clipRenderer.render(&clipPainter);
            clipPainter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            clipPainter.fillRect(clipPix.rect(), Qt::white);
        }
        QPushButton* portCopyBtn = new QPushButton(btnGroup);
        portCopyBtn->setObjectName(QStringLiteral("portCopyBtn"));
        portCopyBtn->setIcon(QIcon(clipPix));
        portCopyBtn->setIconSize({PORT_COPY_ICON_SIZE, PORT_COPY_ICON_SIZE});
        portCopyBtn->setFixedSize(PORT_COPY_BTN_W, PORT_COPY_BTN_H);
        portCopyBtn->setCursor(Qt::PointingHandCursor);
        portCopyBtn->setToolTip(tr("Copy to Clipboard"));
        connect(portCopyBtn, &QPushButton::clicked, this, [this]()
        {
            if (m_natPmpManager != nullptr && m_natPmpManager->forwardedPort() > 0)
            {
                QApplication::clipboard()->setText(QString::number(m_natPmpManager->forwardedPort()));
            }
        });
        btnGroupLayout->addWidget(portCopyBtn);

        portRowLayout->addWidget(btnGroup, 0, Qt::AlignVCenter);
        portRowLayout->addStretch();
        advancedPlusLayout->addWidget(m_settingsPortRow);
        m_settingsPortRow->setVisible(false);

        if (m_natPmpManager != nullptr)
        {
            connect(m_natPmpManager, &NatPmpManager::portAcquired, this, [this](const int port)
            {
                if (m_settingsPortLabel != nullptr)
                {
                    m_settingsPortLabel->setText(QString::number(port));
                }
                if (m_settingsPortRow != nullptr)
                {
                    m_settingsPortRow->setVisible(true);
                }
            });
            connect(m_natPmpManager, &NatPmpManager::portLost, this, [this]()
            {
                if (m_settingsPortRow != nullptr)
                {
                    m_settingsPortRow->setVisible(false);
                }
            });
            connect(m_natPmpManager, &NatPmpManager::natpmpcMissing, this, [this]()
            {
                if (m_settingsPortRow != nullptr)
                {
                    m_settingsPortRow->setVisible(false);
                }
            });
            if (m_natPmpManager->forwardedPort() > 0)
            {
                m_settingsPortLabel->setText(QString::number(m_natPmpManager->forwardedPort()));
                m_settingsPortRow->setVisible(true);
            }
        }
    }

    //  Custom DNS
    {
        addDivider(advancedPlusLayout, networkCard);

        auto [dnsRow, dnsRl] = makeSettingRow(networkCard,
                                              tr("Custom DNS"),
                                              tr("Override the VPN DNS with your own resolver(s). "
                                                 "Separate multiple addresses with a comma."));
        dnsRl->setContentsMargins(SETTING_ROW_H_MARGIN, SETTING_ROW_V_MARGIN,
                                  SETTING_ROW_H_MARGIN, DNS_ROW_BOT_MARGIN);
        m_dnsToggle = new ToggleWithStatus(dnsRow);
        dnsRl->addWidget(m_dnsToggle);
        advancedPlusLayout->addWidget(dnsRow);

        QWidget* dnsAddrRow = new QWidget(networkCard);
        m_dnsAddrRow = dnsAddrRow;
        dnsAddrRow->setVisible(false);
        QHBoxLayout* dnsAddrRl = new QHBoxLayout(dnsAddrRow);
        dnsAddrRl->setContentsMargins(SETTING_ROW_H_MARGIN, 0, SETTING_ROW_H_MARGIN, DNS_ADDR_BOT_MARGIN);
        m_dnsEdit = new QLineEdit(dnsAddrRow);
        m_dnsEdit->setPlaceholderText(QStringLiteral("e.g. 1.1.1.1,8.8.8.8"));
        m_dnsEdit->setObjectName(QStringLiteral("settingsDnsEdit"));
        dnsAddrRl->addWidget(m_dnsEdit);
        m_dnsApplyBtn = new QPushButton(tr("Apply"), dnsAddrRow);
        m_dnsApplyBtn->setObjectName(QStringLiteral("secondaryButton"));
        m_dnsApplyBtn->setFixedHeight(DNS_APPLY_BTN_HEIGHT);
        dnsAddrRl->addWidget(m_dnsApplyBtn);
        advancedPlusLayout->addWidget(dnsAddrRow);
        addQuickSetting({.id = QuickSettingIds::CUSTOM_DNS, .label = tr("Custom DNS"),
                         .section = Section::Vpn, .kind = Kind::CustomDns, .row = dnsRow,
                         .control = m_dnsToggle, .dnsEdit = m_dnsEdit, .dnsApply = m_dnsApplyBtn,
                         .plusOnly = true});

        connect(m_dnsToggle, &ToggleWithStatus::toggled, this, [this, dnsAddrRow](const bool on)
        {
            if (on == false && m_manager->currentState() != VpnState::Disconnected)
            {
                m_dnsToggle->blockSignals(true);
                m_dnsToggle->setOn(true, false);
                m_dnsToggle->blockSignals(false);

                showReconnectDialog(tr("Custom DNS"), [this, dnsAddrRow]()
                {
                    dnsAddrRow->setVisible(false);
                    m_dnsToggle->blockSignals(true);
                    m_dnsToggle->setOn(false, true);
                    m_dnsToggle->blockSignals(false);
                    m_sequencePending = true;
                    m_manager->applyConfigValueAndReconnect(QStringLiteral("custom-dns"), QStringLiteral("off"));
                });
                return;
            }

            dnsAddrRow->setVisible(on);
            if (on == false)
            {
                m_manager->applyConfigValue(QStringLiteral("custom-dns"), QStringLiteral("off"));
            }
        });

        connect(m_dnsApplyBtn, &QPushButton::clicked, this, [this]()
        {
            const QString dns = CliSettings::normalizeDnsList(m_dnsEdit->text());
            if (dns.isEmpty()) return;

            const QString cliValue = QStringLiteral("--dns %1 on").arg(dns);

            if (m_manager->currentState() != VpnState::Disconnected)
            {
                showReconnectDialog(tr("Custom DNS"), [this, cliValue]()
                {
                    m_sequencePending = true;
                    m_manager->applyConfigValueAndReconnect(
                        QStringLiteral("custom-dns"), cliValue);
                });
                return;
            }

            m_manager->applyConfigValue(QStringLiteral("custom-dns"), cliValue);
        });
    }

}


void SettingsPage::updateAutoConnectRowVisibility() const
{
    if (m_autoConnectRow == nullptr) return;
    const bool show = m_autoStartToggle != nullptr && m_autoStartToggle->isOn();
    m_autoConnectRow->setVisible(show);
    // If auto-start is turned off, also disable auto-connect and persist that.
    if (show == false && m_autoConnectToggle != nullptr && m_autoConnectToggle->isOn())
    {
        m_autoConnectToggle->setOn(false, false);
        AppConfig::instance().setAutoConnect(false);
    }
    updateAutoConnectServerRow();
}

void SettingsPage::updateAutoConnectServerButton() const
{
    if (m_autoConnectServerButton == nullptr) return;
    const QString key = AppConfig::instance().autoConnectServer();
    const QString name = StartupServerDialog::displayName(key);
    m_autoConnectServerButton->ensurePolished();

    const QIcon flag = StartupServerDialog::icon(key);
    if (flag.isNull() == true)
    {
        m_autoConnectServerButton->setIcon(QIcon());
    }
    else
    {
        // The flag at the left of a wider icon: the rest is the gap.
        const qreal dpr = m_autoConnectServerButton->devicePixelRatioF();
        QPixmap icon = blankPixmap(QSizeF(SERVER_FLAG_WIDTH + SERVER_FLAG_GAP, SERVER_FLAG_HEIGHT), dpr);
        QPainter painter(&icon);
        painter.drawPixmap(0, 0, flag.pixmap(QSize(SERVER_FLAG_WIDTH, SERVER_FLAG_HEIGHT), dpr));
        painter.end();
        m_autoConnectServerButton->setIcon(QIcon(icon));
    }

    // The name in what the button's flag and padding leave of its room.
    const QFontMetrics metrics = m_autoConnectServerButton->fontMetrics();
    const int around = m_autoConnectServerButton->sizeHint().width()
                     - metrics.horizontalAdvance(m_autoConnectServerButton->text());
    const int textWidth = std::min(SERVER_BUTTON_TEXT_MAX_WIDTH, m_serverButtonRoom - around);
    m_autoConnectServerButton->setText(metrics.elidedText(name, Qt::ElideRight, textWidth));
    updateAutoConnectServerRow();
}

void SettingsPage::updateAutoConnectServerRow() const
{
    if (m_autoConnectServerRow == nullptr) return;

    const bool autoConnectOn = m_autoConnectToggle != nullptr && m_autoConnectToggle->isOn();
    const bool autoStartOn   = m_autoStartToggle   != nullptr && m_autoStartToggle->isOn();
    const bool show          = autoStartOn && autoConnectOn;
    m_autoConnectServerRow->setVisible(show);

    if (m_autoConnectServerButton == nullptr) return;

    // Free plans connect wherever Proton chooses.
    const bool isFree = m_manager->accountType() == AccountType::Free;
    m_autoConnectServerButton->setEnabled(isFree == false);
    const QString name = StartupServerDialog::displayName(AppConfig::instance().autoConnectServer());
    QString tip;
    if (isFree == true)
    {
        tip = tr("Free plans connect to a server chosen by Proton. Upgrade your plan to choose a server.");
    }
    else if (m_autoConnectServerButton->text() != name)
    {
        // The name is cut short on the button.
        tip = name;
    }
    m_autoConnectServerRow->setToolTip(tip);
}

SettingsPage::SettingsPage(VpnManager* manager, NatPmpManager* natPmpManager, QWidget* parent)
    : QWidget(parent), m_manager(manager), m_natPmpManager(natPmpManager)
{
    QVBoxLayout* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // The title and, in a narrow window, the section switcher under it: in a
    // column like the sections', so they line up with the cards.
    QWidget* top = new QWidget(this);
    m_topRow = new QHBoxLayout(top);
    m_topRow->setContentsMargins(PAGE_MARGIN, PAGE_MARGIN, PAGE_MARGIN, SECTION_GAP);
    m_topColumn = new QWidget(top);
    m_topRow->addWidget(m_topColumn);
    m_topLayout = new QVBoxLayout(m_topColumn);
    m_topLayout->setContentsMargins(0, 0, 0, 0);
    m_topLayout->setSpacing(TITLE_SPACING);
    QLabel* titleLabel = new QLabel(tr("Settings"), m_topColumn);
    titleLabel->setObjectName(QStringLiteral("sectionTitle"));
    m_topLayout->addWidget(titleLabel);
    outerLayout->addWidget(top);

    m_bodyLayout = new QHBoxLayout();
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(0);
    outerLayout->addLayout(m_bodyLayout, 1);

    // The section switcher; addSection() gives it a button for each section,
    // and setWideLayout() puts it in place.
    m_nav = new QWidget(this);
    m_nav->setObjectName(QStringLiteral("settingsNav"));
    m_nav->setAttribute(Qt::WA_StyledBackground);
    m_navLayout = new QBoxLayout(QBoxLayout::LeftToRight, m_nav);
    m_navLayout->setSpacing(NAV_SPACING);
    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);

    m_sections = new QStackedWidget(this);
    m_bodyLayout->addWidget(m_sections, 1);

    buildVpnSection();
    buildAppSection();
    buildAppearanceSection();
    buildSectionNav();
    setWideLayout(false);
    markContainers(this);

    updatePlusSectionState();

    connect(m_manager, &VpnManager::settingsReady,    this, &SettingsPage::onSettingsReady);
    connect(m_manager, &VpnManager::accountTypeReady, this, [this](AccountType)
    {
        updatePlusSectionState();
        updateAutoConnectServerRow();
    });
    connect(m_manager, &VpnManager::cliVersionReady,  this, [this](const QString& v)
    {
        m_installedCliVersion = v;
    });
    connect(m_manager, &VpnManager::configApplied, this, &SettingsPage::maybeWarnReconnect);

    connect(m_manager, &VpnManager::connectionStateChanged, this,
            [this](const VpnState state, const QString&)
    {
        const bool transitioning = state == VpnState::Connecting
                                || state == VpnState::Disconnecting;

        if (m_sequencePending == true && transitioning == false)
        {
            if (state == VpnState::Connected || state == VpnState::Error)
            {
                m_sequencePending = false;
                refresh();
            }
            else
            {
                m_vpnCard->setEnabled(false);
                m_refreshBtn->setEnabled(false);
            }
            return;
        }

        m_vpnCard->setEnabled(transitioning == false);
        m_refreshBtn->setEnabled(transitioning == false);
        if (transitioning == false)
        {
            updatePlusSectionState();
        }
    });

    {
        const VpnState s = m_manager->currentState();
        const bool transitioning = s == VpnState::Connecting
                                || s == VpnState::Disconnecting;
        if (transitioning == true)
        {
            m_vpnCard->setEnabled(false);
            m_refreshBtn->setEnabled(false);
        }
    }

    m_spinnerTimer = new QTimer(this);
    m_spinnerTimer->setInterval(SPINNER_INTERVAL_MS);
    connect(m_spinnerTimer, &QTimer::timeout, this, [this]()
    {
        m_spinnerFrame = (m_spinnerFrame + 1) % kSpinnerFrameCount;
        m_statusLabel->setText(
            tr("%1 Loading settings\u2026").arg(QString::fromUtf8(kSpinnerFrames[m_spinnerFrame])));
    });
}

// ============================================================
// SettingsPage slots
// ============================================================

// Each button shows its section, and the section shown checks its button.
void SettingsPage::buildSectionNav()
{
    connect(m_navGroup, &QButtonGroup::idClicked, m_sections, &QStackedWidget::setCurrentIndex);
    connect(m_sections, &QStackedWidget::currentChanged, this, [this](const int index)
    {
        QAbstractButton* button = m_navGroup->button(index);
        if (button != nullptr)
        {
            button->setChecked(true);
        }
        // Its rows were last fitted to another section's width.
        fitRows();
    });
}

// The section switcher as a list beside the sections, or as a segmented
// control under the title.
void SettingsPage::setWideLayout(const bool wide)
{
    if (m_wideLayout == wide) return;
    m_wideLayout = wide;

    if (wide == true)
    {
        m_topLayout->removeWidget(m_nav);
        m_bodyLayout->insertWidget(0, m_nav, 0, Qt::AlignTop);
        m_nav->setFixedWidth(WIDE_NAV_WIDTH);
        m_navLayout->setDirection(QBoxLayout::TopToBottom);
        m_navLayout->setContentsMargins(0, 0, 0, 0);
        m_topColumn->setMaximumWidth(QWIDGETSIZE_MAX);
    }
    else
    {
        m_bodyLayout->removeWidget(m_nav);
        m_topLayout->addWidget(m_nav);
        m_nav->setMinimumWidth(0);
        m_nav->setMaximumWidth(QWIDGETSIZE_MAX);
        m_navLayout->setDirection(QBoxLayout::LeftToRight);
        m_navLayout->setContentsMargins(NAV_PADDING, NAV_PADDING, NAV_PADDING, NAV_PADDING);
        m_topColumn->setMaximumWidth(CONTENT_MAX_WIDTH);
    }

    setStyleProperty(m_nav, "wide", wide);
    const QList<QAbstractButton*> buttons = m_navGroup->buttons();
    for (QAbstractButton* button : buttons)
    {
        button->setIcon(wide == true ? m_navIcons.value(m_navGroup->id(button)) : QIcon());
        // Their look depends on the switcher's.
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
    // Once the sections have their new width.
    QTimer::singleShot(0, this, &SettingsPage::fitRows);
}

void SettingsPage::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    setWideLayout(width() >= WIDE_LAYOUT_MIN_WIDTH);
}

void SettingsPage::refresh()
{
    setLoading(true);
    m_manager->fetchSettings();
}

bool SettingsPage::eventFilter(QObject* obj, QEvent* event)
{
    // The section shown changed width: the window, or its scroll bar coming or going.
    if (event->type() == QEvent::Resize)
    {
        const QScrollArea* scroll = qobject_cast<QScrollArea*>(m_sections->currentWidget());
        if (scroll != nullptr && obj == scroll->viewport())
        {
            fitRows();
        }
    }
    return QWidget::eventFilter(obj, event);
}

void SettingsPage::updatePlusSectionState() const
{
    const bool isFree = m_manager->accountType() == AccountType::Free;

    // A free account sees each group of Plus settings folded away under its
    // "Available to Plus Members" header, and faded and disabled when opened.
    auto applyToSection = [&](QWidget* section, PlusDivider* divider)
    {
        if (section == nullptr || divider == nullptr) return;
        divider->setVisible(isFree);
        section->setVisible(isFree == false || divider->isExpanded() == true);
        // Room under the divider; without it, the gap before the settings is
        // the usual one before a section.
        section->layout()->setContentsMargins(0, isFree == true ? SECTION_SPACING : 0, 0, 0);
        section->setEnabled(isFree == false);
        if (isFree == true)
        {
            QGraphicsOpacityEffect* effect = qobject_cast<QGraphicsOpacityEffect*>(section->graphicsEffect());
            if (effect == nullptr)
            {
                effect = new QGraphicsOpacityEffect(section);
                section->setGraphicsEffect(effect);
            }
            effect->setOpacity(PLUS_SECTION_DISABLED_OPACITY);
        }
        else
        {
            section->setGraphicsEffect(nullptr);
        }
    };

    applyToSection(m_plusSection,         m_plusDivider);
    applyToSection(m_advancedPlusSection, m_advancedPlusDivider);
    applyToSection(m_appPlusSection,      m_appPlusDivider);
    applyToSection(m_appearancePlusSection, m_appearancePlusDivider);
}

void SettingsPage::setLoading(const bool loading)
{
    m_refreshBtn->setEnabled(loading == false);
    if (loading == true)
    {
        m_spinnerFrame = 0;
        m_statusLabel->setText(tr("%1 Loading settings\u2026").arg(QString::fromUtf8(kSpinnerFrames[0])));
        m_spinnerTimer->start();
    }
    else
    {
        m_spinnerTimer->stop();
        m_statusLabel->setText(cliNote());

        if (m_vpnCard != nullptr)
        {
            const VpnState s = m_manager->currentState();
            const bool transitioning = s == VpnState::Connecting
                                    || s == VpnState::Disconnecting;
            if (transitioning == false)
            {
                m_vpnCard->setEnabled(true);
            }
        }
    }
    const bool controlsEnabled = loading == false;
    m_cliControls->setEnabled(controlsEnabled);
    if (m_killSwitchToggle != nullptr)
    {
        m_killSwitchToggle->setEnabled(controlsEnabled);
    }
    if (m_autoStartToggle != nullptr)
    {
        m_autoStartToggle->setEnabled(controlsEnabled);
    }
    if (m_notificationsToggle != nullptr)
    {
        m_notificationsToggle->setEnabled(controlsEnabled);
    }
    if (m_recentConnectionsSpinBox != nullptr)
    {
        m_recentConnectionsSpinBox->setEnabled(controlsEnabled);
    }
    if (m_dnsToggle != nullptr)
    {
        m_dnsToggle->setEnabled(controlsEnabled);
    }
    if (m_dnsApplyBtn != nullptr)
    {
        m_dnsApplyBtn->setEnabled(controlsEnabled);
    }
}

void SettingsPage::onSettingsReady(const QMap<QString, QString>& info)
{
    setLoading(false);

    auto val = [&](const QString& key)
    {
        return info.value(key).toLower().trimmed();
    };

    if (m_killSwitchToggle != nullptr && m_killSwitchSubPanel != nullptr)
    {
        const bool ksOn = val(QStringLiteral("kill-switch")) == QLatin1String("standard");
        m_killSwitchToggle->blockSignals(true);
        m_killSwitchToggle->setOn(ksOn, false);
        m_killSwitchToggle->blockSignals(false);
        m_killSwitchSubPanel->setVisible(ksOn);
    }

    // Custom DNS
    const QString dns = info.value(QStringLiteral("custom-dns")).trimmed();
    const bool dnsOn = dns.isEmpty() == false
        && dns.toLower() != QLatin1String("disabled")
        && dns.toLower() != QLatin1String("off")
        && dns.toLower() != QLatin1String("none");
    m_dnsToggle->setOn(dnsOn, false);
    // setOn() does not emit toggled(), so the server field has to follow by
    // hand; otherwise a saved custom DNS shows as on with no way to see or
    // edit its servers.
    m_dnsAddrRow->setVisible(dnsOn);
    // "on" alone means enabled with no servers to show.
    if (dnsOn == true && dns.toLower() != QLatin1String("on"))
    {
        m_dnsEdit->setText(dns);
    }
    else
    {
        m_dnsEdit->clear();
    }

    updatePlusSectionState();
}

// ---------------------------------------------------------------------------
// Auto-start helpers (XDG autostart .desktop file)
// ---------------------------------------------------------------------------

// The entry lives where PlatformUtils::autostartFilePath() says: in the
// Flatpak that is the host's autostart directory, not the sandbox's own
// config directory, which no desktop reads.
bool SettingsPage::autoStartEnabled()
{
    return QFileInfo::exists(PlatformUtils::autostartFilePath());
}

bool SettingsPage::setAutoStart(const bool enable, QString& errorOut)
{
    const QString filePath = PlatformUtils::autostartFilePath();

    if (enable == true)
    {
        // Load the bundled .desktop template.
        QFile templateFile(QStringLiteral(":/autostart/proton-vpn-qt.desktop"));
        if (templateFile.open(QIODevice::ReadOnly) == false)
        {
            errorOut = tr("Could not read the autostart template resource.");
            return false;
        }
        QString content = QString::fromUtf8(templateFile.readAll());
        templateFile.close();

        // Substitute the executable path placeholder.
        content.replace(QStringLiteral("@EXEC@"), PlatformUtils::autostartExecCommand());

        if (DRY_RUN_MODE == true)
        {
            DBG_SETTINGS(QStringLiteral("[DRY RUN] Would write autostart file: ") + filePath);
            return true;
        }

        // Ensure the autostart directory exists.
        QDir targetDir = QFileInfo(filePath).dir();
        if (targetDir.mkpath(targetDir.absolutePath()) == false)
        {
            errorOut = tr("Could not create the autostart directory.");
            return false;
        }

        QFile outFile(filePath);
        if (outFile.open(QIODevice::WriteOnly | QIODevice::Truncate) == false)
        {
            errorOut = tr("Could not write the autostart file: %1").arg(outFile.errorString());
            return false;
        }
        outFile.write(content.toUtf8());
        outFile.close();
    }
    else
    {
        if (DRY_RUN_MODE == true)
        {
            DBG_SETTINGS(QStringLiteral("[DRY RUN] Would remove autostart file: ") + filePath);
            return true;
        }

        if (QFileInfo::exists(filePath) == true && QFile::remove(filePath) == false)
        {
            errorOut = tr("Could not remove the autostart file: %1").arg(filePath);
            return false;
        }
    }

    return true;
}

