#pragma once

#include <QDialog>
#include <QElapsedTimer>
#include "../rating/serverRater.h"

class QLabel;
class QPushButton;
class QTimer;
class VpnManager;

// The progress of a server measurement (see ServerRater): a spinner, what is
// being done and a Cancel button. Closes when the measurement has ended and
// the VPN is back as it was.
class MeasureDialog : public QDialog
{
    Q_OBJECT

public:
    // Measures a city, a country (empty city) or every server (empty country
    // code). First explains why it cannot start, when it cannot, and asks
    // when the VPN is connected, as the measurement changes the connection
    // for a while, and before a country's download test, which can take
    // hours. Afterwards says what went wrong, if anything did. True when
    // results were saved.
    static bool run(VpnManager* manager, ServerRater::Kind kind, const QString& countryCode, const QString& city,
                    QWidget* parent);

protected:
    // Esc and the window's close button cancel, as the Cancel button does.
    void reject() override;

private:
    MeasureDialog(ServerRater* rater, ServerRater::Kind kind, const QString& place, QWidget* parent);

    ServerRater* m_rater;
    ServerRater::Kind m_kind;
    // Since a country's download test began, for the time it has left.
    QElapsedTimer m_sinceStart;
    QLabel* m_spinner;
    QLabel* m_stage;
    QLabel* m_progress;
    QPushButton* m_cancelButton;
    QTimer* m_spinnerTimer;
    int m_spinnerFrame = 0;
    bool m_ended = false;
    bool m_ok = false;
    QString m_message;
};
