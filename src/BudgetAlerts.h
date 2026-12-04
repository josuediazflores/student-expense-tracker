#pragma once

// Budget and bill alerts: what BudgetController::alerts returns, and the helpers that remember
// which alerts the student dismissed or was already told about. Qt Core only, because
// BudgetController.h includes this file and the View must not see a Model header.

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

enum class AlertKind { Passed, BillDue, Nearing };  // also the banner's order

struct BudgetAlert {
    AlertKind kind = AlertKind::Nearing;
    QString key;         // the same alert in the same period always has the same key
    QDate until;         // the period's last day: the budget's end date or the bill's due date
    QString amount;      // "$3.15 over", "$0.00 left", "$15.00 left", "$650.00"
    QString text;        // "Groceries · over its $50.00 budget"
    QString statusText;  // "Over", "Used up", "Watch", "Bill due"
    QString notifyTitle;
    QString notifyBody;
};

constexpr int kDefaultAlertPercent = 80;
constexpr int kMinAlertPercent = 50;
constexpr int kMaxAlertPercent = 100;
constexpr int kAlertPercentStep = 5;

// A percent from kMin to kMax; anything else (0 from a bad setting, 120, 49) gives kDefault.
int validAlertPercent(int percent);
// What the alert memory stores for an alert: until as yyyy-MM-dd, one space, then the key.
QString alertMemoryEntry(const BudgetAlert &alert);
// Drops entries whose until is before today, and entries that don't start with a valid date.
QStringList forgetEndedAlerts(const QStringList &entries, const QDate &today);
// The alerts whose memory entry is not in entries, in their order.
QVector<BudgetAlert> alertsNotIn(const QVector<BudgetAlert> &alerts, const QStringList &entries);
