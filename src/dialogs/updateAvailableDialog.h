#pragma once

#include <QDialog>
#include <QString>

#include "../releaseFeed.h"

// Shown when a newer version of the app is found on startup.
class UpdateAvailableDialog : public QDialog
{
    Q_OBJECT

public:
    // Download opens the release's page, or the releases list for a release
    // without one.
    explicit UpdateAvailableDialog(const QString& currentVersion,
                                   const ReleaseFeed::NewRelease& release,
                                   QWidget* parent = nullptr);
};
