#pragma once

// Monthly subscriptions: what one is, and the date math that decides when it charges. Pure
// functions of the saved data and a day, like DiningPoints.

#include <QDate>
#include <QString>
#include <QVector>

constexpr qsizetype maxSubscriptionNameLength = 60;

struct Subscription {
    QString name;            // trimmed, 1..60 characters; unique among subscriptions ignoring case
    qint64 amountCents = 0;  // whole cents, more than 0
    QString category;        // trimmed; empty means uncategorized
    int billingDay = 1;      // 1..31; a shorter month charges on its last day
    QDate lastChargedMonth;  // valid, day 1: the latest month already charged (or skipped at the start)
};

// The subscription an expense of this name is a charge of: the one named like it, ignoring case
// (active names are unique that way), or -1 for no match or an empty name.
qsizetype subscriptionNamed(const QVector<Subscription> &subscriptions, const QString &name);
// billingDay in year/month, or the month's last day when the month is shorter.
QDate subscriptionChargeDate(int billingDay, int year, int month);
// The charge date in the month after lastChargedMonth (may be before today when posting is behind).
QDate nextSubscriptionCharge(const Subscription &s);
// Every charge not yet posted on or before today, oldest first, one per month after lastChargedMonth.
QVector<QDate> dueSubscriptionCharges(const Subscription &s, const QDate &today);
// lastChargedMonth for one added from the card on today: the month before its first charge,
// which is the billing day's next date counting today.
QDate subscriptionStartMonth(int billingDay, const QDate &today);
