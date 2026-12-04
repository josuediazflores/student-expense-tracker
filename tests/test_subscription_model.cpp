// The subscription rules the Model enforces: BudgetModel's addSubscription, replaceSubscription,
// removeSubscription, chargeSubscription and subscriptionsMonthlyCents. What a subscription must
// satisfy (with the exact error text), what a rejection leaves behind, and how a charge becomes
// an ordinary expense. Built from docs/plans/subscriptions.md ("Interfaces"). The date math lives
// in test_subscriptions.cpp.
#include "doctest.h"

#include "BudgetModel.h"
#include "Subscriptions.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <limits>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

Subscription sub(const QString &name = QStringLiteral("Netflix"), qint64 cents = 1549,
                 int billingDay = 5, const QDate &lastChargedMonth = QDate(2026, 9, 1),
                 const QString &category = QStringLiteral("Subscriptions")) {
    Subscription s;
    s.name = name;
    s.amountCents = cents;
    s.category = category;
    s.billingDay = billingDay;
    s.lastChargedMonth = lastChargedMonth;
    return s;
}

// Checks that a subscription is refused with exactly this error and that nothing changed.
void checkRejected(const Subscription &s, const QString &expectedError) {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    QString error = QStringLiteral("untouched");
    CHECK_FALSE(model.addSubscription(s, &error));
    CHECK(error == expectedError);
    REQUIRE(model.subscriptions().size() == 1);
    CHECK(model.subscriptions().first().name == QStringLiteral("Spotify"));
    CHECK(model.subscriptions().first().amountCents == 1099);
}
}  // namespace

TEST_CASE("a new model has no subscriptions") {
    BudgetModel model;
    CHECK(model.subscriptions().isEmpty());
}

TEST_CASE("addSubscription stores the subscription with its name and category trimmed") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addSubscription(sub(QStringLiteral("  Netflix  "), 1549, 5, d(2026, 9, 1),
                                      QStringLiteral("  Subscriptions ")),
                                  &error));
    REQUIRE(model.subscriptions().size() == 1);
    const Subscription &stored = model.subscriptions().first();
    CHECK(stored.name == QStringLiteral("Netflix"));
    CHECK(stored.category == QStringLiteral("Subscriptions"));
    CHECK(stored.amountCents == 1549);
    CHECK(stored.billingDay == 5);
    CHECK(stored.lastChargedMonth == d(2026, 9, 1));
}

TEST_CASE("addSubscription keeps subscriptions in the order added") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Zed"))));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Alpha"))));
    REQUIRE(model.subscriptions().size() == 2);
    CHECK(model.subscriptions().at(0).name == QStringLiteral("Zed"));
    CHECK(model.subscriptions().at(1).name == QStringLiteral("Alpha"));
}

TEST_CASE("addSubscription accepts an empty category, a 60-character name, day 1 and day 31") {
    BudgetModel model;
    CHECK(model.addSubscription(sub(QStringLiteral("None"), 100, 1, d(2026, 9, 1), QString())));
    CHECK(model.addSubscription(sub(QString(60, QLatin1Char('a')), 100, 31)));
    CHECK(model.subscriptions().size() == 2);
    CHECK(model.subscriptions().first().category.isEmpty());
}

TEST_CASE("addSubscription rejects an empty name") {
    checkRejected(sub(QString()), QStringLiteral("Give the subscription a name."));
}

TEST_CASE("addSubscription rejects a name of only spaces") {
    checkRejected(sub(QStringLiteral("   ")), QStringLiteral("Give the subscription a name."));
}

TEST_CASE("addSubscription rejects a name of 61 characters") {
    checkRejected(sub(QString(61, QLatin1Char('a'))),
                  QStringLiteral("A name cannot be longer than 60 characters."));
}

TEST_CASE("addSubscription rejects an amount of zero") {
    checkRejected(sub(QStringLiteral("Netflix"), 0),
                  QStringLiteral("Enter an amount more than $0.00."));
}

TEST_CASE("addSubscription rejects a negative amount") {
    checkRejected(sub(QStringLiteral("Netflix"), -1),
                  QStringLiteral("Enter an amount more than $0.00."));
}

TEST_CASE("addSubscription rejects billing day 0") {
    checkRejected(sub(QStringLiteral("Netflix"), 1549, 0),
                  QStringLiteral("Pick a day from 1 to 31."));
}

TEST_CASE("addSubscription rejects billing day 32") {
    checkRejected(sub(QStringLiteral("Netflix"), 1549, 32),
                  QStringLiteral("Pick a day from 1 to 31."));
}

TEST_CASE("addSubscription rejects a name another subscription has, ignoring case and spaces at the ends") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"))));
    QString error;
    CHECK_FALSE(model.addSubscription(sub(QStringLiteral("netflix")), &error));
    CHECK(error == QStringLiteral("You already have a subscription called netflix."));
    CHECK_FALSE(model.addSubscription(sub(QStringLiteral("  NETFLIX  ")), &error));
    CHECK(error == QStringLiteral("You already have a subscription called NETFLIX."));
    CHECK(model.subscriptions().size() == 1);
}

TEST_CASE("addSubscription rejects an invalid last charged month") {
    checkRejected(sub(QStringLiteral("Netflix"), 1549, 5, QDate()),
                  QStringLiteral("A subscription's last charged month is not valid."));
}

TEST_CASE("addSubscription rejects a last charged month that is not the first day of a month") {
    checkRejected(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 2)),
                  QStringLiteral("A subscription's last charged month is not valid."));
}

TEST_CASE("addSubscription rejects amounts that add up past the largest whole-cent total") {
    BudgetModel model;
    REQUIRE(model.addSubscription(
        sub(QStringLiteral("Big"), std::numeric_limits<qint64>::max() - 10)));
    CHECK_FALSE(model.addSubscription(sub(QStringLiteral("Small"), 100)));
    CHECK(model.subscriptions().size() == 1);
}

TEST_CASE("replaceSubscription keeps its own name without clashing") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    QString error;
    CHECK(model.replaceSubscription(0, sub(QStringLiteral("netflix"), 1799, 12), &error));
    CHECK(model.subscriptions().at(0).name == QStringLiteral("netflix"));
    CHECK(model.subscriptions().at(0).amountCents == 1799);
    CHECK(model.subscriptions().at(0).billingDay == 12);
    CHECK(model.subscriptions().at(1).name == QStringLiteral("Spotify"));
}

TEST_CASE("replaceSubscription refuses renaming onto another subscription's name") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    QString error;
    CHECK_FALSE(model.replaceSubscription(1, sub(QStringLiteral(" NETFLIX "), 1099), &error));
    CHECK(error == QStringLiteral("You already have a subscription called NETFLIX."));
    CHECK(model.subscriptions().at(1).name == QStringLiteral("Spotify"));
    CHECK(model.subscriptions().at(1).amountCents == 1099);
}

TEST_CASE("replaceSubscription refuses a bad index and changes nothing") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    CHECK_FALSE(model.replaceSubscription(1, sub(QStringLiteral("Other"))));
    CHECK_FALSE(model.replaceSubscription(-1, sub(QStringLiteral("Other"))));
    REQUIRE(model.subscriptions().size() == 1);
    CHECK(model.subscriptions().first().name == QStringLiteral("Netflix"));
}

TEST_CASE("replaceSubscription applies the add rules and leaves the old one on a rejection") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    QString error;
    CHECK_FALSE(model.replaceSubscription(0, sub(QStringLiteral("Netflix"), 0), &error));
    CHECK(error == QStringLiteral("Enter an amount more than $0.00."));
    CHECK(model.subscriptions().first().amountCents == 1549);
}

TEST_CASE("removeSubscription removes it and keeps every expense") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"))));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    REQUIRE(model.addExpense(QStringLiteral("15.49"), d(2026, 10, 5), QStringLiteral("Subscriptions"),
                             QStringList(), QStringLiteral("Netflix"), QString()));
    REQUIRE(model.addExpense(QStringLiteral("4.00"), d(2026, 10, 6)));
    const QVector<Expense> before = model.expenses();
    const DecimalCents spendingBefore = model.totalSpendingCents();

    QString error;
    CHECK(model.removeSubscription(0, &error));
    REQUIRE(model.subscriptions().size() == 1);
    CHECK(model.subscriptions().first().name == QStringLiteral("Spotify"));
    REQUIRE(model.expenses().size() == before.size());
    for (qsizetype i = 0; i < before.size(); ++i) {
        CHECK(model.expenses().at(i).name == before.at(i).name);
        CHECK(model.expenses().at(i).date == before.at(i).date);
        CHECK(model.expenses().at(i).amountCents == before.at(i).amountCents);
        CHECK(model.expenses().at(i).category == before.at(i).category);
    }
    CHECK(model.totalSpendingCents() == spendingBefore);
}

TEST_CASE("removeSubscription refuses a bad index and changes nothing") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"))));
    CHECK_FALSE(model.removeSubscription(1));
    CHECK_FALSE(model.removeSubscription(-1));
    CHECK(model.subscriptions().size() == 1);
}

TEST_CASE("chargeSubscription appends one expense with the subscription's own values") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1),
                                      QStringLiteral("Subscriptions"))));
    const QDate expectedDate = nextSubscriptionCharge(model.subscriptions().first());
    CHECK(expectedDate == d(2026, 10, 5));

    QString error;
    REQUIRE(model.chargeSubscription(0, &error));
    REQUIRE(model.expenses().size() == 1);
    const Expense &charge = model.expenses().first();
    CHECK(charge.name == QStringLiteral("Netflix"));
    CHECK(charge.amountCents == DecimalCents(static_cast<qint64>(1549)));
    CHECK(charge.category == QStringLiteral("Subscriptions"));
    CHECK(charge.tags.isEmpty());
    CHECK(charge.note.isEmpty());
    CHECK(charge.date == expectedDate);
}

TEST_CASE("chargeSubscription moves lastChargedMonth one month on") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1))));
    REQUIRE(model.chargeSubscription(0));
    CHECK(model.subscriptions().first().lastChargedMonth == d(2026, 10, 1));
    CHECK(nextSubscriptionCharge(model.subscriptions().first()) == d(2026, 11, 5));
}

TEST_CASE("chargeSubscription rolls December over to January of the next year") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 31, d(2026, 12, 1))));
    REQUIRE(model.chargeSubscription(0));
    CHECK(model.subscriptions().first().lastChargedMonth == d(2027, 1, 1));
    CHECK(model.expenses().first().date == d(2027, 1, 31));
}

TEST_CASE("idempotent: charging moves the month, so the same month is never charged twice") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1))));
    const QDate today = d(2026, 12, 3);

    REQUIRE(model.chargeSubscription(0));
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().at(0).date == d(2026, 10, 5));
    // October is no longer due: only November is left.
    CHECK(dueSubscriptionCharges(model.subscriptions().first(), today) ==
          QVector<QDate>{d(2026, 11, 5)});

    REQUIRE(model.chargeSubscription(0));
    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(1).date == d(2026, 11, 5));
    CHECK(model.expenses().at(0).date != model.expenses().at(1).date);
}

TEST_CASE("after charging every due month nothing is due") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1))));
    const QDate today = d(2026, 12, 3);
    const int due = static_cast<int>(dueSubscriptionCharges(model.subscriptions().first(), today).size());
    CHECK(due == 2);
    for (int i = 0; i < due; ++i)
        REQUIRE(model.chargeSubscription(0));
    CHECK(dueSubscriptionCharges(model.subscriptions().first(), today).isEmpty());
    CHECK(model.expenses().size() == 2);
}

TEST_CASE("chargeSubscription grows total spending by the amount") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1))));
    CHECK(model.totalSpendingCents() == 0);
    REQUIRE(model.chargeSubscription(0));
    CHECK(model.totalSpendingCents() == 1549);
    REQUIRE(model.chargeSubscription(0));
    CHECK(model.totalSpendingCents() == 3098);
}

TEST_CASE("chargeSubscription charges the subscription at the given index") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    REQUIRE(model.chargeSubscription(1));
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().first().name == QStringLiteral("Spotify"));
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 9, 1));
    CHECK(model.subscriptions().at(1).lastChargedMonth == d(2026, 10, 1));
}

TEST_CASE("chargeSubscription refuses a bad index and adds nothing") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"))));
    CHECK_FALSE(model.chargeSubscription(1));
    CHECK_FALSE(model.chargeSubscription(-1));
    CHECK(model.expenses().isEmpty());
    CHECK(model.subscriptions().first().lastChargedMonth == d(2026, 9, 1));
}

TEST_CASE("subscriptionsMonthlyCents sums the amounts") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Gym"), 100)));
    CHECK(model.subscriptionsMonthlyCents() == 2748);
}

TEST_CASE("subscriptionsMonthlyCents is 0 with no subscriptions") {
    BudgetModel model;
    CHECK(model.subscriptionsMonthlyCents() == 0);
}

TEST_CASE("subscriptionsMonthlyCents drops a removed subscription") {
    BudgetModel model;
    REQUIRE(model.addSubscription(sub(QStringLiteral("Netflix"), 1549)));
    REQUIRE(model.addSubscription(sub(QStringLiteral("Spotify"), 1099)));
    REQUIRE(model.removeSubscription(0));
    CHECK(model.subscriptionsMonthlyCents() == 1099);
}
