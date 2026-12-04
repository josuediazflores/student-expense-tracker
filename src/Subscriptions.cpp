#include "Subscriptions.h"

namespace {
QDate firstOfMonth(const QDate &date) { return QDate(date.year(), date.month(), 1); }
}  // namespace

QDate subscriptionChargeDate(int billingDay, int year, int month) {
    const QDate first(year, month, 1);
    return QDate(year, month, qMin(billingDay, first.daysInMonth()));
}

QDate nextSubscriptionCharge(const Subscription &s) {
    const QDate month = s.lastChargedMonth.addMonths(1);
    return subscriptionChargeDate(s.billingDay, month.year(), month.month());
}

QVector<QDate> dueSubscriptionCharges(const Subscription &s, const QDate &today) {
    QVector<QDate> due;
    Subscription walked = s;
    for (QDate next = nextSubscriptionCharge(walked); next <= today;
         next = nextSubscriptionCharge(walked)) {
        due.append(next);
        walked.lastChargedMonth = firstOfMonth(next);
    }
    return due;
}

QDate subscriptionStartMonth(int billingDay, const QDate &today) {
    const QDate thisMonth = subscriptionChargeDate(billingDay, today.year(), today.month());
    // A charge date still ahead this month (or today) is the first one, so last month is the start.
    return firstOfMonth(thisMonth >= today ? today.addMonths(-1) : today);
}
