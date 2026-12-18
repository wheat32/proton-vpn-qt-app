#include "measureDialog.h"
#include "../uiHelpers.h"
#include "../vpnManager.h"
#include "../cli/serverListCache.h"
#include "../cli/statusMonitor.h"
#include "../rating/downloadStats.h"
#include "../rating/ratingFormat.h"

#include <QApplication>
#include <QEventLoop>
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
constexpr qint64 MS_PER_SECOND = 1000;
// How long to wait for the server list before asking about a country's
// download test without its server count.
constexpr int SERVER_LIST_WAIT_MS = 5000;

QString measureTitle(const ServerRater::Kind kind)
{
    return kind == ServerRater::Kind::Latency ? QCoreApplication::translate("MeasureDialog", "Measure Latency")
                                              : QCoreApplication::translate("MeasureDialog", "Measure Download Speed");
}

void inform(QWidget* parent, const ServerRater::Kind kind, const QString& text)
{
    QMessageBox::information(parent, measureTitle(kind), text);
}

// A bold heading, the place when there is one, the body, and Cancel and
// Continue: Continue accepts, Cancel rejects.
bool confirm(const ServerRater::Kind kind, const QString& heading, const QString& place, const QString& body,
             QWidget* parent)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(measureTitle(kind));
    dialog.setModal(true);
    dialog.setMinimumWidth(DIALOG_WIDTH);
    QVBoxLayout* layout = new QVBoxLayout(&dialog);
    layout->setSpacing(DIALOG_SPACING);
    layout->setContentsMargins(DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_MARGIN, DIALOG_BOTTOM_MARGIN);

    QLabel* headingLabel = new QLabel(QStringLiteral("<b>%1</b>").arg(heading.toHtmlEscaped()), &dialog);
    headingLabel->setTextFormat(Qt::RichText);
    headingLabel->setWordWrap(true);
    layout->addWidget(headingLabel);
    if (place.isEmpty() == false)
    {
        QLabel* placeLabel = new QLabel(place, &dialog);
        placeLabel->setObjectName(QStringLiteral("infoKey"));
        placeLabel->setWordWrap(true);
        layout->addWidget(placeLabel);
    }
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

// Asked when the VPN is connected, as the measurement changes the connection.
bool confirmWhileConnected(const ServerRater::Kind kind, const QString& place, const QString& connectedTo,
                           QWidget* parent)
{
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
    return confirm(kind, heading, QString(), body, parent);
}

// Asked before a country's download test, which goes through each of its
// `count` servers (-1 when the server list is not in yet) and can take hours.
// `connectedTo` is empty when the VPN is off.
bool confirmEveryServer(const QString& place, const int count, const QString& connectedTo, QWidget* parent)
{
    const QString heading = count < 0
        ? QCoreApplication::translate("MeasureDialog", "This test can take hours")
        : QCoreApplication::translate("MeasureDialog", "This test takes %1")
              .arg(RatingFormat::roughDuration(static_cast<qint64>(count) * ServerRater::SECONDS_PER_SERVER));
    QString body;
    if (count == 1)
    {
        body = QCoreApplication::translate(
            "MeasureDialog",
            "The app connects to the one online server there, leaving out Secure Core servers, and downloads "
            "test data from Cloudflare's speed test for a few seconds.");
    }
    else if (count > 1)
    {
        body = QCoreApplication::translate(
            "MeasureDialog",
            "The app connects to each of the %Ln online servers there in turn, leaving out Secure Core "
            "servers, and downloads test data from Cloudflare's speed test for a few seconds through each.",
            nullptr, count);
    }
    else
    {
        body = QCoreApplication::translate(
            "MeasureDialog",
            "The app connects to each online server there in turn, leaving out Secure Core servers, and "
            "downloads test data from Cloudflare's speed test for a few seconds through each.");
    }
    body += QStringLiteral("\n\n");
    body += connectedTo.isEmpty() == true
        ? QCoreApplication::translate("MeasureDialog", "When it is done, the app disconnects again.")
        : QCoreApplication::translate("MeasureDialog", "When it is done, the app connects you again to %1. "
                                                       "Your traffic goes through the VPN the whole time.")
              .arg(connectedTo);
    body += QStringLiteral("\n\n")
          + QCoreApplication::translate("MeasureDialog", "You can cancel at any time. The speeds measured until "
                                                         "then are kept.");
    return confirm(ServerRater::Kind::Download, heading, place, body, parent);
}

// The servers a country's download test goes through, reading the server list
// first when it is not in yet; -1 when it cannot be read.
int everyServerCount(const QString& countryCode)
{
    ServerListCache& cache = ServerListCache::instance();
    if (cache.hasServers() == false)
    {
        QEventLoop wait;
        QObject::connect(&cache, &ServerListCache::loaded, &wait, &QEventLoop::quit);
        QTimer::singleShot(SERVER_LIST_WAIT_MS, &wait, &QEventLoop::quit);
        QApplication::setOverrideCursor(Qt::WaitCursor);
        cache.reload();
        wait.exec();
        QApplication::restoreOverrideCursor();
    }
    if (cache.hasServers() == false)
    {
        return -1;
    }
    return static_cast<int>(
        DownloadStats::targets(ServerList::serversAt(cache.servers(), countryCode, QString())).size());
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
    if (state != VpnState::Connected && ServerRater::vpnIsOff(state) == false)
    {
        inform(parent, kind, tr("The VPN is connecting or disconnecting. Try again once it has finished."));
        return false;
    }
    QString connectedTo;
    if (state == VpnState::Connected)
    {
        connectedTo = StatusMonitor::parseServerName(manager->connectedServer());
        if (connectedTo.isEmpty() == true)
        {
            //: Where the VPN connects again after a measurement, when the server's name is
            //: unknown: it completes "connects you again to %1".
            connectedTo = tr("the same place");
        }
    }
    const bool everyServer = kind == ServerRater::Kind::Download && countryCode.isEmpty() == false
        && city.isEmpty() == true;
    if (everyServer == true)
    {
        const int count = everyServerCount(countryCode);
        if (count == 0)
        {
            inform(parent, kind, tr("No servers here are online to measure."));
            return false;
        }
        if (confirmEveryServer(place, count, connectedTo, parent) == false) return false;
    }
    // Through the connection as it is, nothing is switched: nothing to ask about.
    else if (state == VpnState::Connected && rater->measuresThroughConnection(kind, countryCode, city) == false)
    {
        if (confirmWhileConnected(kind, place, connectedTo, parent) == false) return false;
    }

    // A heading of its own: placeName()'s "every server" is worded for the middle of a sentence.
    MeasureDialog dialog(rater, kind, countryCode.isEmpty() == true ? tr("Every server") : place, parent);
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
    : QDialog(parent), m_rater(rater), m_kind(kind), m_spinnerTimer(new QTimer(this))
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
    QLabel* placeLabel = new QLabel(place, this);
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
        const int percent = done * PERCENT / total;
        if (m_kind == ServerRater::Kind::Latency)
        {
            m_progress->setText(tr("%1% done").arg(percent));
        }
        else
        {
            // From the pace so far, once there is one.
            if (m_sinceStart.isValid() == false)
            {
                m_sinceStart.start();
            }
            const qint64 left = done > 0
                ? m_sinceStart.elapsed() / MS_PER_SECOND * (total - done) / done
                : static_cast<qint64>(total) * ServerRater::SECONDS_PER_SERVER;
            m_progress->setText(tr("%1% done, %2 left").arg(percent).arg(RatingFormat::roughDuration(left)));
        }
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
