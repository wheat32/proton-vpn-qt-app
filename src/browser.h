#pragma once

// browser.h
// Opens a web page in the user's browser.

#include <QCoreApplication>
#include <QMessageBox>
#include <QProcess>
#include <QString>
#include <QWidget>
#include "cli/flatpakUtils.h"
#include "debug.h"

namespace Browser
{
// QDesktopServices::openUrl() can silently do nothing on some Wayland
// desktops, so xdg-open is started directly. If even that fails, the page's
// address is shown for the user to open it themselves.
inline void open(const QString& url, QWidget* parent)
{
    const auto [program, args] = buildHostCommand(QStringLiteral("xdg-open"), {url});
    if (QProcess::startDetached(program, args) == true) return;
    DBG_APP(QStringLiteral("Failed to open the browser for ") + url);
    QMessageBox::information(parent, QCoreApplication::translate("Browser", "Open Manually"),
                             QCoreApplication::translate("Browser",
                                                         "Your browser could not be opened. Visit this page:\n\n%1")
                                 .arg(url));
}
} // namespace Browser
