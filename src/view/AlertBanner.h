#pragma once

#include "BudgetAlerts.h"

#include <QVector>
#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;
class QVBoxLayout;

// The card at the top of Home that lists the alerts the student has not dismissed: a category
// near or past its budget, or a bill due in the next 3 days. It also tells the notifier once
// per alert per period. It remembers dismissals and notifications in navigationSettings().
class AlertBanner : public QWidget {
public:
    explicit AlertBanner(QWidget *parent = nullptr);

    // Replaces the rows with these alerts minus the dismissed ones; hides the banner when none
    // are left. today ends the memory of alerts whose period is over.
    void showAlerts(const QVector<BudgetAlert> &alerts, const QDate &today);
    // Called with a title and a body for each alert shown for the first time in its period.
    void setNotifier(std::function<void(const QString &title, const QString &body)> notifier);

private:
    QWidget *makeRow(const BudgetAlert &alert);
    void dismiss(const BudgetAlert &alert);
    void rebuild();

    QVector<BudgetAlert> shown_;
    bool expanded_ = false;
    std::function<void(const QString &, const QString &)> notifier_;
    QVBoxLayout *rows_;
    QPushButton *more_;
    QLabel *key_;
};

// Posts each message as a system notification, or returns an empty function when the platform
// cannot show messages. The tray icon it needs is shown for 10 seconds per message and owned
// by owner.
std::function<void(const QString &, const QString &)> systemAlertNotifier(QObject *owner);
