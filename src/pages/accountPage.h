#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QWidget>
#include "../vpnManager.h"

class AccountAvatar;
class ElideLabel;
class QBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QTimer;
class QToolButton;
class SvgLabel;

// The Account page: who is signed in and on which plan, what the Proton VPN
// CLI allows that plan (the app, an unofficial front-end, can do no more), a
// way to the Proton account website, and signing out.
class AccountPage : public QWidget
{
    Q_OBJECT

public:
    explicit AccountPage(VpnManager* manager, QWidget* parent = nullptr);

    // Asks the CLI for the account name and the plan again.
    void refresh();

signals:
    void signOutRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    VpnManager*    m_manager;
    QScrollArea*   m_scroll = nullptr;
    QToolButton*   m_refreshBtn = nullptr;
    AccountAvatar* m_avatar = nullptr;
    ElideLabel*    m_nameLabel = nullptr;
    QLabel*        m_planBadge = nullptr;
    QLabel*        m_planTitle = nullptr;
    QLabel*        m_planText = nullptr;
    QWidget*       m_featureList = nullptr;
    // Each feature row's icon: a check on Plus, a lock on the free plan.
    QList<SvgLabel*> m_featureIcons;
    // The free plan's note on who decides the plans, with a link to them.
    QWidget*       m_planFooter = nullptr;
    QTimer*        m_spinnerTimer = nullptr;
    int            m_spinnerFrame = 0;

    // The cards whose button stands beside their text while there is room,
    // and under it on a narrow window.
    QBoxLayout*    m_profileRow = nullptr;
    QPushButton*   m_manageBtn = nullptr;
    QBoxLayout*    m_footerRow = nullptr;
    QPushButton*   m_plansBtn = nullptr;
    QBoxLayout*    m_sessionRow = nullptr;
    QPushButton*   m_signOutBtn = nullptr;

    void onInfoReady(const QMap<QString, QString>& info);
    void onAccountTypeReady(AccountType type);
    void showLoading();
    void showName(const QString& text);
    void fitButtons();
};
