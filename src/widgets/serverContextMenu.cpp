#include "serverContextMenu.h"
#include "../appConfig.h"
#include "../favoritesManager.h"
#include "../vpnManager.h"
#include "../dialogs/measureDialog.h"
#include "../dialogs/serverPropertiesDialog.h"

#include <QAction>
#include <QEvent>
#include <QMenu>
#include <QMouseEvent>
#include <optional>

namespace
{
// Where the click that closed the menu landed, when one outside it did.
class ClosingClickWatcher : public QObject
{
public:
    std::optional<QPoint> globalPos;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            const QMouseEvent* mouse = static_cast<const QMouseEvent*>(event);
            const QWidget* menu = static_cast<const QWidget*>(watched);
            if (menu->rect().contains(mouse->position().toPoint()) == false)
            {
                globalPos = mouse->globalPosition().toPoint();
            }
        }
        return false;
    }
};
} // namespace

// static
void ServerContextMenu::exec(VpnManager* manager, const QString& countryCode, const QString& countryName,
                             const QString& city, const QPoint& globalPos, QWidget* window,
                             QWidget* popup)
{
    // Over a popup, as its child: on Wayland a popup opened over another
    // has to name it as its parent.
    QMenu menu(popup != nullptr ? popup : window);
    // Offered wherever the star buttons are: whenever Favorites are on.
    QAction* favoriteAction = nullptr;
    if (AppConfig::instance().favoritesEnabled() == true)
    {
        favoriteAction = menu.addAction(FavoritesManager::instance().isFavorite(countryCode, city) == true
                                            ? tr("Remove from Favorites")
                                            : tr("Add to Favorites"));
        menu.addSeparator();
    }
    QAction* latencyAction = menu.addAction(tr("Measure Latency"));
    QAction* downloadAction = menu.addAction(tr("Measure Download Speed"));
    // It connects to the location, which the CLI turns down on the free plan.
    if (manager->accountType() == AccountType::Free)
    {
        downloadAction->setEnabled(false);
        downloadAction->setToolTip(tr("Choosing where to connect needs a paid plan."));
        menu.setToolTipsVisible(true);
    }
    menu.addSeparator();
    QAction* propertiesAction = menu.addAction(tr("Properties…"));

    ClosingClickWatcher closingClick;
    menu.installEventFilter(&closingClick);
    const QAction* chosen = menu.exec(globalPos);
    if (chosen == nullptr)
    {
        // Closed by a click outside the dropdown as well: that closes the
        // dropdown too, as it would have without the menu.
        if (popup != nullptr && closingClick.globalPos.has_value() == true
            && popup->frameGeometry().contains(*closingClick.globalPos) == false)
        {
            popup->hide();
        }
        return;
    }
    if (chosen == favoriteAction)
    {
        FavoritesManager::instance().toggle(countryCode, countryName, city);
    }
    else
    {
        if (popup != nullptr)
        {
            popup->hide();
        }
        // A measurement shows its results in the Properties window.
        if (chosen != propertiesAction)
        {
            const ServerRater::Kind kind = chosen == latencyAction ? ServerRater::Kind::Latency
                                                                   : ServerRater::Kind::Download;
            if (MeasureDialog::run(manager, kind, countryCode, city, window) == false) return;
        }
        ServerPropertiesDialog dialog(manager, countryCode, countryName, city, window);
        dialog.exec();
    }
}
