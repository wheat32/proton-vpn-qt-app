#include "measureDialog.h"
#include "../uiHelpers.h"
#include "../vpnManager.h"
#include "../cli/statusMonitor.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
constexpr int DIALOG_WIDTH         = 440;
constexpr int DIALOG_MARGIN        = 24;
constexpr int DIALOG_BOTTOM_MARGIN = 20;
constexpr int DIALOG_SPACING       = 12;
constexpr int STAGE_SPACING        = 12;
constexpr int BUTTON_SPACING       = 8;
constexpr int SPINNER_INTERVAL_MS  = 100;
// The spinner, larger than the text beside it.
constexpr double SPINNER_FONT_SCALE = 1.8;
constexpr int PERCENT = 100;

QString measureTitle(const ServerRater::Kind kind)
{
    return kind == ServerRater::Kind::Latency ? QCoreApplication::translate("MeasureDialog", "Measure Latency")
                                              : QCoreApplication::translate("MeasureDialog", "Measure Download Speed");
}

void inform(QWidget* parent, const ServerRater::Kind kind, const QString& text)
{
    QMessageBox::information(parent, measureTitle(kind), text);
}

// Asked when the VPN is connected: Continue accepts, Cancel rejects.
bool confirmWhileConnected(const ServerRater::Kind kind, const QString& place, const QString& connectedTo,
                           QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(measureTitle(kind));
    dialog.setModal(true);
    dialog.setMinimumWidth(DIALOG_WIDTH);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    layout->setSpacing(DIALOG_SPACING);
    layout->setContentsMargins(DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_BOTTOM_MARGIN);

    QString heading;
    QString body;
    if (kind == ServerRater::Kind::Latency)
    {
        heading = QCoreApplication::translate("MeasureDialog", "The VPN will be off while latency is measured");
        body = QCoreApplication::translate(
                   "MeasureDialog",
                   "Latency has to be measured with the VPN disconnected: through it, every server "
                   "would seem as near as the one you are connected to.\n\n"
                   "The app disconnects, measures for a few seconds, then connects you again to %1. "
                   "Until then, your traffic does not go through the VPN.")
                   .arg(connectedTo);
    }
    else
    {
        heading = QCoreApplication::translate("MeasureDialog", "The VPN will switch to %1 for a few seconds")
                      .arg(place);
        body = QCoreApplication::translate(
                   "MeasureDialog",
                   "To measure the download speed, the app connects to %1 and downloads test data from "
                   "Cloudflare's speed test for a few seconds.\n\n"
                   "Then it connects you again to %2. Your traffic goes through the VPN the whole time.")
                   .arg(place, connectedTo);
    }
    QLabel* headingLabel = new QLabel(QStringLiteral("<b>%1</b>").arg(heading.toHtmlEscaped()), &dialog);
    headingLabel->setTextFormat(Qt::RichText);
    headingLabel->setWordWrap(true);
    layout->addWidget(headingLabel);
    QLabel* bodyLabel = new QLabel(body, &dialog);
    bodyLabel->setWordWrap(true);
    layout->addWidget(bodyLabel);

    QHBoxLayout* buttons = new QHBoxLayout();
    buttons->setSpacing(BUTTON_SPACING);
    QPushButton* cancelButton = new QPushButton(QCoreApplication::translate("MeasureDialog", "Cancel"), &dialog);
    cancelButton->setObjectName(QStringLiteral("secondaryButton"));
    QObject::connect(cancelButton, &QPushButton::clicked, &dialog, &QDialog::reject);
    QPushButton* continueButton = new QPushButton(QCoreApplication::translate("MeasureDialog", "Continue"), &dialog);
    continueButton->setObjectName(QStringLiteral("primaryButton"));
    continueButton->setDefault(true);
    QObject::connect(continueButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    const int buttonHeight = continueButton->sizeHint().height();
    cancelButton->setFixedHeight(buttonHeight);
    continueButton->setFixedHeight(buttonHeight);
    buttons->addWidget(cancelButton, 1);
    buttons->addWidget(continueButton, 1);
    layout->addLayout(buttons);

    return dialog.exec() == QDialog::Accepted;
}
} // namespace

// static
bool MeasureDialog::run(VpnManager* manager, const ServerRater::Kind kind, const QString& countryCode,
                        const QString& city, QWidget* parent)
{
    ServerRater* rater = manager->serverRater();
    if (rater->busy() == true)
    {
        inform(parent, kind, tr("A measurement is already running. Try again once it has finished."));
        return false;
    }
    if (kind == ServerRater::Kind::Download && manager->accountType() == AccountType::Free)
    {
        inform(parent, kind, tr("Measuring the download speed connects to the location, and choosing where "
                                "to connect needs a paid plan."));
        return false;
    }
    if (kind == ServerRater::Kind::Latency && countryCode.isEmpty() == true && rater->secondsUntilFullRun() > 0)
    {
        const int wait = rater->secondsUntilFullRun();
        inform(parent, kind,
               wait == 1 ? tr("Every server's latency was measured moments ago. So as not to flood your "
                              "router with connections, try again in 1 second.")
                         : tr("Every server's latency was measured moments ago. So as not to flood your "
                              "router with connections, try again in %n seconds.", nullptr, wait));
        return false;
    }

    const QString place = ServerRater::placeName(countryCode, city);
    const VpnState state = manager->currentState();
    if (state == VpnState::Connected)
    {
        QString connectedTo = StatusMonitor::parseServerName(manager->connectedServer());
        if (connectedTo.isEmpty() == true)
        {
            connectedTo = tr("the same place");
        }
        if (confirmWhileConnected(kind, place, connectedTo, parent) == false) return false;
    }
    else if (ServerRater::vpnIsOff(state) == false)
    {
        inform(parent, kind, tr("The VPN is connecting or disconnecting. Try again once it has finished."));
        return false;
    }

    MeasureDialog dialog(rater, kind, place, parent);
    // Once the dialog is up: an answer that comes at once must find it open.
    QTimer::singleShot(0, &dialog, [rater, kind, countryCode, city]()
    {
        rater->measure(kind, countryCode, city);
    });
    dialog.exec();
    if (dialog.m_message.isEmpty() == false)
    {
        if (dialog.m_ok == true)
        {
            inform(parent, kind, dialog.m_message);
        }
        else
        {
            QMessageBox::warning(parent, measureTitle(kind), dialog.m_message);
        }
    }
    return dialog.m_ok;
}

MeasureDialog::MeasureDialog(ServerRater* rater, const ServerRater::Kind kind, const QString& place,
                             QWidget* parent)
    : QDialog(parent), m_rater(rater), m_spinnerTimer(new QTimer(this))
{
    setWindowTitle(measureTitle(kind));
    setModal(true);
    setFixedWidth(DIALOG_WIDTH);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setSpacing(DIALOG_SPACING);
    layout->setContentsMargins(DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_BOTTOM_MARGIN);

    QLabel* title = new QLabel(kind == ServerRater::Kind::Latency ? tr("Measuring Latency")
                                                                   : tr("Measuring Download Speed"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);
    QLabel* placeLabel = new QLabel(place.left(1).toUpper() + place.mid(1), this);
    placeLabel->setObjectName(QStringLiteral("infoKey"));
    placeLabel->setWordWrap(true);
    layout->addWidget(placeLabel);

    QHBoxLayout* stageRow = new QHBoxLayout();
    stageRow->setSpacing(STAGE_SPACING);
    m_spinner = new QLabel(QString::fromUtf8(kSpinnerFrames[0]), this);
    QFont spinnerFont = m_spinner->font();
    spinnerFont.setPointSizeF(spinnerFont.pointSizeF() * SPINNER_FONT_SCALE);
    m_spinner->setFont(spinnerFont);
    stageRow->addWidget(m_spinner, 0, Qt::AlignVCenter);
    QVBoxLayout* stageText = new QVBoxLayout();
    stageText->setSpacing(0);
    m_stage = new QLabel(tr("Starting…"), this);
    m_stage->setWordWrap(true);
    stageText->addWidget(m_stage);
    m_progress = new QLabel(this);
    m_progress->setObjectName(QStringLiteral("infoKey"));
    m_progress->setVisible(false);
    stageText->addWidget(m_progress);
    stageRow->addLayout(stageText, 1);
    layout->addLayout(stageRow);

    if (kind == ServerRater::Kind::Download)
    {
        QLabel* note = new QLabel(tr("The test data comes from Cloudflare's speed test."), this);
        note->setObjectName(QStringLiteral("infoKey"));
        note->setWordWrap(true);
        layout->addWidget(note);
    }

    QHBoxLayout* buttons = new QHBoxLayout();
    buttons->addStretch();
    m_cancelButton = new QPushButton(tr("Cancel"), this);
    m_cancelButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_cancelButton, &QPushButton::clicked, this, &MeasureDialog::reject);
    buttons->addWidget(m_cancelButton);
    layout->addLayout(buttons);

    m_spinnerTimer->setInterval(SPINNER_INTERVAL_MS);
    connect(m_spinnerTimer, &QTimer::timeout, this, [this]()
    {
        m_spinnerFrame = (m_spinnerFrame + 1) % kSpinnerFrameCount;
        m_spinner->setText(QString::fromUtf8(kSpinnerFrames[m_spinnerFrame]));
    });
    m_spinnerTimer->start();

    connect(m_rater, &ServerRater::stageChanged, this, [this](const QString& text)
    {
        m_stage->setText(text);
        m_progress->setVisible(false);
    });
    connect(m_rater, &ServerRater::progress, this, [this](const int done, const int total)
    {
        if (total <= 0) return;
        m_progress->setText(tr("%1% done").arg(done * PERCENT / total));
        m_progress->setVisible(true);
    });
    connect(m_rater, &ServerRater::finished, this, [this](const bool ok, const QString& message)
    {
        m_ended = true;
        m_ok = ok;
        m_message = message;
        accept();
    });
}

void MeasureDialog::reject()
{
    if (m_ended == true)
    {
        QDialog::reject();
        return;
    }
    // Closed once the VPN is back as it was (finished() follows).
    m_cancelButton->setEnabled(false);
    m_cancelButton->setText(tr("Canceling…"));
    m_rater->cancel();
}
