#include "AlertBanner.h"

#include "Theme.h"

#include <QApplication>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>

namespace {
const QString kDismissed = QStringLiteral("alerts/dismissed");
const QString kNotified = QStringLiteral("alerts/notified");
constexpr int kVisibleRows = 3;
constexpr int kNotificationMs = 10000;

// The stylesheet value that colors the pill, and the icon that says it without color.
QString statusKey(AlertKind kind) {
    switch (kind) {
    case AlertKind::Passed: return QStringLiteral("over");
    case AlertKind::Nearing: return QStringLiteral("watch");
    case AlertKind::BillDue: break;
    }
    return QStringLiteral("bill");
}

QString statusIcon(AlertKind kind) {
    switch (kind) {
    case AlertKind::Passed: return QStringLiteral("!");
    case AlertKind::Nearing: return QStringLiteral("▲");
    case AlertKind::BillDue: break;
    }
    return QStringLiteral("●");
}
}  // namespace

AlertBanner::AlertBanner(QWidget *parent) : QWidget(parent) {
    setObjectName(QStringLiteral("homeAlertBanner"));
    setProperty("pageCard", true);
    setAttribute(Qt::WA_StyledBackground);
    hide();
    auto *card = new QVBoxLayout(this);
    card->setContentsMargins(16, 6, 16, 12);
    card->setSpacing(0);
    rows_ = new QVBoxLayout;
    rows_->setSpacing(0);
    card->addLayout(rows_);
    more_ = new QPushButton;
    more_->setObjectName(QStringLiteral("homeAlertMore"));
    more_->setProperty("pageBack", true);
    more_->setFlat(true);
    connect(more_, &QPushButton::clicked, this, [this] {
        expanded_ = true;
        rebuild();
    });
    card->addWidget(more_, 0, Qt::AlignLeft);
    key_ = makeLabel({}, 11, false, true);
    key_->setObjectName(QStringLiteral("homeAlertKey"));
    key_->setWordWrap(true);
    card->addWidget(key_);
}

void AlertBanner::setNotifier(std::function<void(const QString &, const QString &)> notifier) {
    notifier_ = std::move(notifier);
}

void AlertBanner::showAlerts(const QVector<BudgetAlert> &alerts, const QDate &today) {
    auto settings = navigationSettings();
    const QStringList dismissed = forgetEndedAlerts(settings.value(kDismissed).toStringList(), today);
    QStringList notified = forgetEndedAlerts(settings.value(kNotified).toStringList(), today);
    shown_ = alertsNotIn(alerts, dismissed);
    for (const BudgetAlert &alert : shown_) {
        const QString entry = alertMemoryEntry(alert);
        if (notified.contains(entry)) continue;
        if (notifier_) notifier_(alert.notifyTitle, alert.notifyBody);
        notified.append(entry);
    }
    settings.setValue(kDismissed, dismissed);
    settings.setValue(kNotified, notified);
    expanded_ = false;
    rebuild();
}

void AlertBanner::dismiss(const BudgetAlert &alert) {
    auto settings = navigationSettings();
    QStringList dismissed = settings.value(kDismissed).toStringList();
    dismissed.append(alertMemoryEntry(alert));
    settings.setValue(kDismissed, dismissed);
    shown_.removeIf([&alert](const BudgetAlert &other) { return other.key == alert.key; });
    rebuild();
}

void AlertBanner::rebuild() {
    // The row that was clicked is still running its handler, so the rows go later; out of the
    // layout and parentless, they are gone from the banner at once.
    while (auto *item = rows_->takeAt(0)) {
        if (QWidget *row = item->widget()) {
            row->hide();
            row->setParent(nullptr);
            row->deleteLater();
        }
        delete item;
    }
    setVisible(!shown_.isEmpty());
    const int count = expanded_ ? int(shown_.size()) : qMin(int(shown_.size()), kVisibleRows);
    bool hasCategory = false;
    for (int i = 0; i < count; ++i) {
        rows_->addWidget(makeRow(shown_.at(i)));
        hasCategory = hasCategory || shown_.at(i).kind != AlertKind::BillDue;
    }
    more_->setVisible(count < shown_.size());
    more_->setText(QStringLiteral("Show %1 more").arg(shown_.size() - count));
    key_->setVisible(hasCategory);
    key_->setText(QStringLiteral("Watch means a category reached your %1% alert. Used up and Over "
                                 "mean it reached or went past its budget.").arg(alertThresholdPercent()));
}

// Amount first and bold with the status pill beside it, the text under them, and a round
// dismiss button at the right.
QWidget *AlertBanner::makeRow(const BudgetAlert &alert) {
    auto *row = new QWidget;
    row->setObjectName(QStringLiteral("homeAlertRow"));
    row->setProperty("recentExpenseRow", true);
    row->setAccessibleName(QStringLiteral("%1, %2, %3").arg(alert.statusText, alert.amount, alert.text));
    auto *line = new QHBoxLayout(row);
    line->setContentsMargins(2, 8, 2, 8);
    line->setSpacing(10);

    auto *amount = makeRowLabel(alert.amount, 17, true, false);
    amount->setObjectName(QStringLiteral("homeAlertAmount"));
    auto *status = new QLabel(QStringLiteral("%1 %2").arg(statusIcon(alert.kind), alert.statusText));
    status->setObjectName(QStringLiteral("homeAlertStatus"));
    status->setProperty("status", statusKey(alert.kind));
    status->setTextFormat(Qt::PlainText);
    status->setAccessibleName(QStringLiteral("Status: %1").arg(alert.statusText));
    status->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    top->addWidget(amount, 1);
    top->addWidget(status, 0, Qt::AlignVCenter);

    auto *text = makeRowLabel(alert.text, 11, false, true);
    text->setObjectName(QStringLiteral("homeAlertText"));
    auto *details = new QVBoxLayout;
    details->setSpacing(2);
    details->addLayout(top);
    details->addWidget(text);
    line->addLayout(details, 1);

    auto *dismissButton = makeRoundButton(QStringLiteral("✕"), QStringLiteral("homeAlertDismiss"),
                                          QStringLiteral("Dismiss alert: %1").arg(alert.text));
    connect(dismissButton, &QPushButton::clicked, this, [this, alert] { dismiss(alert); });
    line->addWidget(dismissButton, 0, Qt::AlignTop);
    return row;
}

std::function<void(const QString &, const QString &)> systemAlertNotifier(QObject *owner) {
    if (!QSystemTrayIcon::isSystemTrayAvailable() || !QSystemTrayIcon::supportsMessages()) return {};
    // One icon for every message. The system only posts from a visible icon, so it is hidden
    // again once the message has had its time on screen.
    // The app sets no window icon, and the tray refuses to show without one.
    QIcon icon = QApplication::windowIcon();
    if (icon.isNull()) icon = QApplication::style()->standardIcon(QStyle::SP_MessageBoxInformation);
    auto *tray = new QSystemTrayIcon(icon, owner);
    auto *hideLater = new QTimer(tray);
    hideLater->setSingleShot(true);
    QObject::connect(hideLater, &QTimer::timeout, tray, &QSystemTrayIcon::hide);
    return [tray, hideLater](const QString &title, const QString &body) {
        tray->show();
#ifdef Q_OS_MACOS
        // Qt's macOS plugin removes the notification after this timeout; 0 leaves it in
        // Notification Center.
        constexpr int messageMs = 0;
#else
        constexpr int messageMs = kNotificationMs;
#endif
        tray->showMessage(title, body, QSystemTrayIcon::Information, messageMs);
        hideLater->start(kNotificationMs);
    };
}
