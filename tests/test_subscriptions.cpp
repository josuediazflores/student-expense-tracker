// The subscriptions date math: the charge date in a month (a short month charges on its last
// day), the next charge after the last charged month, every charge due by today (catch-up, the
// clock running backwards), and the start month for one added from the card. Built from
// docs/plans/subscriptions.md ("Interfaces" and "Review Focus" 1 and 4). Every date is fixed so
// no test depends on the day it runs.
#include "doctest.h"

#include "Subscriptions.h"

#include <QDate>
#include <QString>
#include <QVector>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

Subscription sub(int billingDay, const QDate &lastChargedMonth) {
    Subscription s;
    s.name = QStringLiteral("Netflix");
    s.amountCents = 1549;
    s.category = QStringLiteral("Subscriptions");
    s.billingDay = billingDay;
    s.lastChargedMonth = lastChargedMonth;
    return s;
}

using Dates = QVector<QDate>;
}  // namespace

TEST_CASE("charge date: day 31 in April is April 30") {
    CHECK(subscriptionChargeDate(31, 2027, 4) == d(2027, 4, 30));
}

TEST_CASE("charge date: day 31 in a 31-day month stays on the 31st") {
    CHECK(subscriptionChargeDate(31, 2027, 1) == d(2027, 1, 31));
    CHECK(subscriptionChargeDate(31, 2027, 3) == d(2027, 3, 31));
}

TEST_CASE("charge date: February 2027 charges on the 28th") {
    CHECK(subscriptionChargeDate(31, 2027, 2) == d(2027, 2, 28));
    CHECK(subscriptionChargeDate(29, 2027, 2) == d(2027, 2, 28));
}

TEST_CASE("charge date: February 2028 (a leap year) charges on the 29th") {
    CHECK(subscriptionChargeDate(31, 2028, 2) == d(2028, 2, 29));
    CHECK(subscriptionChargeDate(29, 2028, 2) == d(2028, 2, 29));
}

TEST_CASE("charge date: day 30 in February is the month's last day") {
    CHECK(subscriptionChargeDate(30, 2027, 2) == d(2027, 2, 28));
    CHECK(subscriptionChargeDate(30, 2028, 2) == d(2028, 2, 29));
}

TEST_CASE("charge date: day 15 and day 1 are unchanged in any month") {
    CHECK(subscriptionChargeDate(15, 2027, 2) == d(2027, 2, 15));
    CHECK(subscriptionChargeDate(15, 2026, 12) == d(2026, 12, 15));
    CHECK(subscriptionChargeDate(1, 2027, 2) == d(2027, 2, 1));
    CHECK(subscriptionChargeDate(1, 2027, 1) == d(2027, 1, 1));
}

TEST_CASE("next charge: the month after the last charged month") {
    CHECK(nextSubscriptionCharge(sub(5, d(2026, 9, 1))) == d(2026, 10, 5));
}

TEST_CASE("next charge: a short month after the last charged month is clamped") {
    CHECK(nextSubscriptionCharge(sub(31, d(2027, 1, 1))) == d(2027, 2, 28));
    CHECK(nextSubscriptionCharge(sub(31, d(2028, 1, 1))) == d(2028, 2, 29));
    CHECK(nextSubscriptionCharge(sub(31, d(2027, 3, 1))) == d(2027, 4, 30));
}

TEST_CASE("next charge: December rolls to January of the next year") {
    CHECK(nextSubscriptionCharge(sub(15, d(2026, 12, 1))) == d(2027, 1, 15));
}

TEST_CASE("next charge: after a clamped February the next month is back on the 31st") {
    CHECK(nextSubscriptionCharge(sub(31, d(2027, 2, 1))) == d(2027, 3, 31));
}

TEST_CASE("due charges: none when the next charge is after today") {
    // Last charged Nov, next is Dec 5, today is Dec 4.
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 11, 1)), d(2026, 12, 4)).isEmpty());
}

TEST_CASE("due charges: the charge on its own day counts") {
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 11, 1)), d(2026, 12, 5)) == Dates{d(2026, 12, 5)});
}

TEST_CASE("due charges: catch-up posts each missed month once, oldest first") {
    // Last charged Sep, day 5, today Dec 3: Oct 5 and Nov 5 only; Dec 5 is still ahead.
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 9, 1)), d(2026, 12, 3)) ==
          Dates{d(2026, 10, 5), d(2026, 11, 5)});
}

TEST_CASE("due charges: catch-up includes today's charge when the day has come") {
    CHECK(dueSubscriptionCharges(sub(3, d(2026, 9, 1)), d(2026, 12, 3)) ==
          Dates{d(2026, 10, 3), d(2026, 11, 3), d(2026, 12, 3)});
}

TEST_CASE("due charges: catch-up across a year boundary") {
    CHECK(dueSubscriptionCharges(sub(10, d(2026, 11, 1)), d(2027, 2, 10)) ==
          Dates{d(2026, 12, 10), d(2027, 1, 10), d(2027, 2, 10)});
}

TEST_CASE("due charges: the clock going backwards posts nothing") {
    // Last charged Dec 2026, so the next is Jan 2027; today is back in November 2026.
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 12, 1)), d(2026, 11, 20)).isEmpty());
    // Today is in the last charged month itself, before and after its billing day.
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 12, 1)), d(2026, 12, 1)).isEmpty());
    CHECK(dueSubscriptionCharges(sub(5, d(2026, 12, 1)), d(2026, 12, 31)).isEmpty());
}

TEST_CASE("due charges: day 31 catch-up follows each month's length") {
    // Last charged Dec 2026; today is Apr 30 2027, which is April's 31st date.
    CHECK(dueSubscriptionCharges(sub(31, d(2026, 12, 1)), d(2027, 4, 30)) ==
          Dates{d(2027, 1, 31), d(2027, 2, 28), d(2027, 3, 31), d(2027, 4, 30)});
}

TEST_CASE("due charges: day 31 does not charge on Apr 29, the day before April's last day") {
    CHECK(dueSubscriptionCharges(sub(31, d(2027, 3, 1)), d(2027, 4, 29)).isEmpty());
}

TEST_CASE("start month: a day after today's day starts last month, so the first charge is this month") {
    // Today Dec 3, day 5: first charge Dec 5, so the month before it is Nov.
    CHECK(subscriptionStartMonth(5, d(2026, 12, 3)) == d(2026, 11, 1));
}

TEST_CASE("start month: a day equal to today's day starts last month, so it charges today") {
    CHECK(subscriptionStartMonth(3, d(2026, 12, 3)) == d(2026, 11, 1));
    // Today is the charge: it is due right away.
    Subscription s = sub(3, subscriptionStartMonth(3, d(2026, 12, 3)));
    CHECK(dueSubscriptionCharges(s, d(2026, 12, 3)) == Dates{d(2026, 12, 3)});
}

TEST_CASE("start month: a day before today's day starts this month, so the first charge is next month") {
    CHECK(subscriptionStartMonth(5, d(2026, 12, 10)) == d(2026, 12, 1));
    Subscription s = sub(5, subscriptionStartMonth(5, d(2026, 12, 10)));
    CHECK(dueSubscriptionCharges(s, d(2026, 12, 10)).isEmpty());
    CHECK(nextSubscriptionCharge(s) == d(2027, 1, 5));
}

TEST_CASE("start month: January looks back to December of the year before") {
    CHECK(subscriptionStartMonth(5, d(2027, 1, 3)) == d(2026, 12, 1));
}

TEST_CASE("start month: day 31 on Feb 28 2027 counts as the month's 31st, so it starts January") {
    CHECK(subscriptionStartMonth(31, d(2027, 2, 28)) == d(2027, 1, 1));
    Subscription s = sub(31, subscriptionStartMonth(31, d(2027, 2, 28)));
    CHECK(dueSubscriptionCharges(s, d(2027, 2, 28)) == Dates{d(2027, 2, 28)});
}

TEST_CASE("start month: day 31 on Apr 30 charges today, so it starts March") {
    CHECK(subscriptionStartMonth(31, d(2027, 4, 30)) == d(2027, 3, 1));
}
