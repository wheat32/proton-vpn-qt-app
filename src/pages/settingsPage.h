#pragma once

#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QComboBox>
#include <QVBoxLayout>
#include <QTimer>
#include <functional>
#include <tuple>
#include <utility>
#include "../vpnManager.h"
#include "../cli/natpmpManager.h"
#include "../widgets/quickSettingSource.h"
#include "../widgets/toggleWithStatus.h"

class CollapsibleSection;
class PlusDivider;
class QButtonGroup;
class QResizeEvent;
class QStackedWidget;
class QToolButton;

class CliSettingControls;
class GlobeAnimationCombo;
class NumberSpinner;

// ---------------------------------------------------------------------------
// SettingsPage
// ---------------------------------------------------------------------------
class SettingsPage : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsPage(VpnManager* manager, NatPmpManager* natPmpManager, QWidget* parent = nullptr);
    void refresh();
    // Every setting on this page, for the VPN page's quick settings to show
    // the ones chosen with each row's right-click menu.
    [[nodiscard]] const QList<QuickSettingSource>& quickSettingSources() const { return m_quickSettingSources; }

signals:
    void recentConnectionsCleared();
    void locationPickerVisibilityChanged(bool visible);
    void globeSettingsChanged();
    void favoritesDropdownVisibilityChanged(bool visible);
    void favoritesEnabledChanged(bool enabled);
    void favoritesCleared();
    void countriesSidebarVisibilityChanged(bool visible);
    // Which quick settings to show changed, or whether to show them at all.
    void quickSettingsChanged();
    // How often the connection status is checked in the background changed
    // (AppConfig::statusCheck()).
    void statusCheckChanged();

private:
    VpnManager* m_manager;
    NatPmpManager* m_natPmpManager = nullptr;
    // The VPN section's toggles and combo boxes made by makeToggleRow() and
    // makeComboRow().
    CliSettingControls* m_cliControls = nullptr;

    // Custom DNS widgets
    ToggleWithStatus* m_dnsToggle = nullptr;
    QLineEdit* m_dnsEdit = nullptr;
    QWidget* m_dnsAddrRow = nullptr; // the server field and Apply, shown while custom DNS is on
    QPushButton* m_dnsApplyBtn = nullptr;

    // Port forwarding toggle
    ToggleWithStatus* m_portForwardingToggle = nullptr;
    QWidget* m_settingsPortRow = nullptr;
    QLabel*  m_settingsPortLabel = nullptr;

    // Kill switch toggle + collapsible radio-button sub-panel
    ToggleWithStatus* m_killSwitchToggle   = nullptr;
    QWidget*      m_killSwitchSubPanel = nullptr;
    // True while an applyConfigValueAndReconnect() sequence is in flight;
    // keeps the VPN settings disabled through the Disconnected interim.
    bool m_sequencePending = false;

    // Auto-start (XDG autostart .desktop file)
    ToggleWithStatus* m_autoStartToggle = nullptr;
    QWidget* m_autoStartRow = nullptr;

    // Auto-connect on startup (shown only when auto-start is on)
    ToggleWithStatus* m_autoConnectToggle = nullptr;
    QWidget* m_autoConnectRow = nullptr;

    // Auto-connect server, chosen in a StartupServerDialog (shown only when
    // auto-connect is on)
    QWidget*     m_autoConnectServerRow    = nullptr;
    QPushButton* m_autoConnectServerButton = nullptr;

    // Desktop notifications
    ToggleWithStatus* m_notificationsToggle = nullptr;

    // The theme: picked with preview tiles, kept in a hidden combo box that
    // the quick settings copy as they do any other.
    QComboBox* m_themeCombo = nullptr;
    QButtonGroup* m_themeTiles = nullptr;
    GlobeAnimationCombo* m_globeCombo = nullptr;
    ToggleWithStatus* m_globePauseToggle = nullptr;
    // Pause When Unfocused only applies while the globe can show.
    void updateGlobePauseToggle() const;
    [[nodiscard]] static QString globeDescription();

    // Recent connections count (0 = disabled)
    NumberSpinner* m_recentConnectionsSpinBox = nullptr;

    // "Clear history" row – shown only when history is non-empty
    QWidget* m_clearRecentRow = nullptr;

    // "Clear favorites" row – shown only when favorites is non-empty
    QWidget* m_clearFavoritesRow = nullptr;

    // "Show Favorites Dropdown" toggle in the Appearance section – disabled
    // when the Favorites system is turned off from the App section.
    QWidget*          m_showFavoritesDropdownRow    = nullptr;
    ToggleWithStatus* m_showFavoritesDropdownToggle = nullptr;

    // The VPN section's Plus settings, and the Plus settings inside its
    // Advanced section
    QWidget*     m_plusSection         = nullptr;
    PlusDivider* m_plusDivider         = nullptr;
    QWidget*     m_advancedPlusSection = nullptr;
    PlusDivider* m_advancedPlusDivider = nullptr;

    // Everything in the VPN section but its note and Refresh button:
    // disabled en masse while the VPN is connecting or disconnecting.
    QWidget* m_vpnCard = nullptr;

    // Plus-only settings (App section)
    QWidget*     m_appPlusSection = nullptr;
    PlusDivider* m_appPlusDivider = nullptr;

    // Plus-only settings (Appearance section)
    QWidget*     m_appearancePlusSection = nullptr;
    PlusDivider* m_appearancePlusDivider = nullptr;

    // Installed CLI version (cached when cliVersionReady fires)
    QString m_installedCliVersion;

    // The VPN section's note on where its settings live, which shows the
    // progress while they are read, and the button that reads them again.
    QToolButton* m_refreshBtn = nullptr;
    QLabel* m_statusLabel = nullptr;
    QTimer* m_spinnerTimer = nullptr;
    int m_spinnerFrame = 0;

    // The sections (VPN, App, Appearance), each a scrolling column of cards,
    // and the buttons that switch between them: a segmented control under
    // the title, or in a wide window a list beside the settings.
    QStackedWidget* m_sections   = nullptr;
    QWidget*        m_nav        = nullptr;
    QBoxLayout*     m_navLayout  = nullptr;
    QButtonGroup*   m_navGroup   = nullptr;
    QList<QIcon>    m_navIcons;
    QHBoxLayout*    m_topRow     = nullptr;
    QWidget*        m_topColumn  = nullptr;
    QVBoxLayout*    m_topLayout  = nullptr;
    QHBoxLayout*    m_bodyLayout = nullptr;
    bool            m_wideLayout = true;
    // Adds a section and its button; returns the column its cards go in.
    std::pair<QWidget*, QVBoxLayout*> addSection(const QString& name, const QString& iconResource);
    void buildSectionNav();
    void setWideLayout(bool wide);

    // Section builders, called from the constructor.
    void buildVpnSection();
    void buildAppSection();
    void buildAppearanceSection();
    // Adds an uppercase section title, with room before it unless it is the
    // first thing in the layout.
    static void addSectionHeader(QWidget* parent, QVBoxLayout* layout, const QString& title);
    // Adds an empty "infoCard" to hold one section's rows.
    static std::pair<QWidget*, QVBoxLayout*> addSectionCard(QWidget* parent, QVBoxLayout* layout);
    CollapsibleSection* addAdvancedSection(QWidget* parent, QVBoxLayout* layout, const QString& summary);
    std::tuple<PlusDivider*, QWidget*, QVBoxLayout*> addPlusSection(QWidget* parent, QVBoxLayout* layout);
    void addThemeRow(QWidget* card, QVBoxLayout* cardLayout);
    void addAboutRow(QWidget* card, QVBoxLayout* cardLayout);
    // Where the VPN section's settings live, under its title.
    [[nodiscard]] static QString cliNote();

    // Rows whose control is wide (a dropdown or a button): it goes under the
    // row's text when there is not room beside it (see fitRows()).
    struct FitRow
    {
        QBoxLayout* layout;
        QWidget* control;
    };
    QList<FitRow> m_fitRows;
    // The width the startup server's button has under its row's text.
    int m_serverButtonRoom = QWIDGETSIZE_MAX;
    void fitRow(QBoxLayout* layout, QWidget* control);
    void fitRows();
    // The space right of each section's column: the wide layout's share of what
    // centering the list and column together leaves over.
    void setSurfaceRightMargins(int right) const;

    QList<QuickSettingSource> m_quickSettingSources;
    // Lists a setting for the quick settings, and gives its row the
    // right-click menu that adds it to them or takes it out.
    void addQuickSetting(const QuickSettingSource& source);

    // Helpers
    QWidget* makeToggleRow(QWidget* parent, const QString& label, const QString& desc,
                           const QString& cliKey,
                           const QString& onValue = QStringLiteral("on"),
                           bool requiresReconnect = false);
    QWidget* makeComboRow(QWidget* parent, const QString& label, const QString& desc,
                          const QString& cliKey, const QStringList& labels,
                          const QStringList& cliValues, bool requiresReconnect = false);
    // Shows the standard "Apply & Reconnect" dialog for any setting
    // that cannot be changed while the VPN is active.  onAccept is called if
    // the user clicks the primary button; nothing extra is called on dismiss.
    void showReconnectDialog(const QString& settingLabel,
                             const std::function<void()>& onAccept);
    static void addDivider(QVBoxLayout* layout, QWidget* parent);
    void updatePlusSectionState() const;
    void maybeWarnReconnect(const QString& cliOutput);

    // Auto-start helpers
    static bool autoStartEnabled();
    static bool setAutoStart(bool enable, QString& errorOut);
    void updateAutoConnectRowVisibility() const;
    void updateAutoConnectServerRow() const;
    // Shows the chosen server on its button.
    void updateAutoConnectServerButton() const;

    void onSettingsReady(const QMap<QString, QString>& settings);
    void setLoading(bool loading);
    bool eventFilter(QObject* obj, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
};
