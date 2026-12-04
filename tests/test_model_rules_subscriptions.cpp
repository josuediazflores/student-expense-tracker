// The subscription rules that moved into the Model: subscriptionNamed (Subscriptions.h) and
// BudgetModel::chargeDueSubscription / chargeDueSubscriptions. Expected values come from the
// controller helpers they replace (subscriptionChargedBy, chargeDue, and the loop in
// postDueSubscriptions), so the move keeps today's behaviour. Includes Model headers only.
#include "doctest.h"

#include "BudgetModel.h"
#include "Subscriptions.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <limits>
#include <optional>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

Subscription sub(const QString &name, qint64 cents = 1549, int billingDay = 5,
                 const QDate &lastChargedMonth = QDate(2026, 9, 1)) {
    Subscription s;
    s.name = name;
    s.amountCents = cents;
    s.category = QStringLiteral("Subscriptions");
    s.billingDay = billingDay;
    s.lastChargedMonth = lastChargedMonth;
    return s;
}

QVector<Subscription> named(std::initializer_list<const char *> names) {
    QVector<Subscription> list;
    for (const char *name : names) list.append(sub(QString::fromLatin1(name)));
    return list;
}

void add(BudgetModel &model, const Subscription &s) {
    QString error;
    REQUIRE_MESSAGE(model.addSubscription(s, &error), error.toStdString());
}
}  // namespace

// ---- subscriptionNamed -----------------------------------------------------------------------

TEST_CASE("model rules subscriptionNamed finds a subscription by its exact name") {
    const QVector<Subscription> list = named({"Netflix", "Spotify", "iCloud"});
    CHECK(subscriptionNamed(list, QStringLiteral("Netflix")) == 0);
    CHECK(subscriptionNamed(list, QStringLiteral("Spotify")) == 1);
    CHECK(subscriptionNamed(list, QStringLiteral("iCloud")) == 2);
}

TEST_CASE("model rules subscriptionNamed ignores case") {
    const QVector<Subscription> list = named({"Netflix", "Spotify"});
    CHECK(subscriptionNamed(list, QStringLiteral("SPOTIFY")) == 1);
    CHECK(subscriptionNamed(list, QStringLiteral("netflix")) == 0);
}

TEST_CASE("model rules subscriptionNamed returns minus one when no name matches") {
    const QVector<Subscription> list = named({"Netflix", "Spotify"});
    CHECK(subscriptionNamed(list, QStringLiteral("Hulu")) == -1);
    CHECK(subscriptionNamed(list, QStringLiteral("Netflix Premium")) == -1);
    CHECK(subscriptionNamed(list, QStringLiteral("Net")) == -1);
}

TEST_CASE("model rules subscriptionNamed returns minus one for an empty name") {
    CHECK(subscriptionNamed(named({"Netflix"}), QString()) == -1);
    CHECK(subscriptionNamed(named({"Netflix"}), QStringLiteral("")) == -1);
}

TEST_CASE("model rules subscriptionNamed returns minus one with no subscriptions") {
    CHECK(subscriptionNamed(QVector<Subscription>(), QStringLiteral("Netflix")) == -1);
}

TEST_CASE("model rules subscriptionNamed returns the first match when two names differ only by case") {
    const QVector<Subscription> list = named({"Hulu", "Netflix", "NETFLIX"});
    CHECK(subscriptionNamed(list, QStringLiteral("netflix")) == 1);
}

// ---- chargeDueSubscription -------------------------------------------------------------------

TEST_CASE("model rules chargeDueSubscription catches up every missed month and returns the count") {
    // Billing day 5, last charged September: Oct 5 and Nov 5 are due on Dec 3; Dec 5 is not yet.
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1)));

    QString error;
    const std::optional<int> added = model.chargeDueSubscription(0, d(2026, 12, 3), &error);

    REQUIRE(added.has_value());
    CHECK(*added == 2);
    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).date == d(2026, 10, 5));
    CHECK(model.expenses().at(1).date == d(2026, 11, 5));
    CHECK(model.expenses().at(0).name == QStringLiteral("Netflix"));
    CHECK(model.expenses().at(0).amountCents == DecimalCents(1549));
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("model rules chargeDueSubscription charges a month on its billing day itself") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 10, 1)));

    const std::optional<int> added = model.chargeDueSubscription(0, d(2026, 11, 5));

    REQUIRE(added.has_value());
    CHECK(*added == 1);
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("model rules chargeDueSubscription returns zero and changes nothing when no month is due") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 11, 1)));

    const std::optional<int> added = model.chargeDueSubscription(0, d(2026, 12, 3));

    REQUIRE(added.has_value());
    CHECK(*added == 0);
    CHECK(model.expenses().isEmpty());
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("model rules chargeDueSubscription only touches the subscription at the index") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1)));
    add(model, sub(QStringLiteral("Spotify"), 1099, 5, d(2026, 9, 1)));

    const std::optional<int> added = model.chargeDueSubscription(1, d(2026, 12, 3));

    REQUIRE(added.has_value());
    CHECK(*added == 2);
    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).name == QStringLiteral("Spotify"));
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 9, 1));
    CHECK(model.subscriptions().at(1).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("model rules chargeDueSubscription returns nothing with the reason when a charge fails") {
    // One charge of nearly the largest total fits; the second pushes total spending past it.
    BudgetModel model;
    add(model, sub(QStringLiteral("Big"), std::numeric_limits<qint64>::max() - 10, 5, d(2026, 9, 1)));

    QString error;
    const std::optional<int> added = model.chargeDueSubscription(0, d(2026, 12, 3), &error);

    CHECK_FALSE(added.has_value());
    CHECK(error == QStringLiteral("Total spending is too large."));
}

TEST_CASE("model rules chargeDueSubscription accepts a null error pointer on failure") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Big"), std::numeric_limits<qint64>::max() - 10, 5, d(2026, 9, 1)));

    CHECK_FALSE(model.chargeDueSubscription(0, d(2026, 12, 3)).has_value());
}

// ---- chargeDueSubscriptions ------------------------------------------------------------------

TEST_CASE("model rules chargeDueSubscriptions returns the total added across every subscription") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1)));   // Oct 5, Nov 5
    add(model, sub(QStringLiteral("Spotify"), 1099, 2, d(2026, 11, 1)));  // Dec 2
    add(model, sub(QStringLiteral("iCloud"), 299, 20, d(2026, 11, 1)));   // nothing due

    QString error;
    const std::optional<int> added = model.chargeDueSubscriptions(d(2026, 12, 3), &error);

    REQUIRE(added.has_value());
    CHECK(*added == 3);
    CHECK(model.expenses().size() == 3);
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
    CHECK(model.subscriptions().at(1).lastChargedMonth == d(2026, 12, 1));
    CHECK(model.subscriptions().at(2).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("model rules chargeDueSubscriptions posts subscriptions in order") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 10, 1)));  // Nov 5
    add(model, sub(QStringLiteral("Spotify"), 1099, 2, d(2026, 10, 1)));  // Nov 2

    REQUIRE(model.chargeDueSubscriptions(d(2026, 11, 30)).has_value());

    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).name == QStringLiteral("Netflix"));
    CHECK(model.expenses().at(1).name == QStringLiteral("Spotify"));
}

TEST_CASE("model rules chargeDueSubscriptions returns zero when nothing is due") {
    BudgetModel model;
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 11, 1)));

    const std::optional<int> added = model.chargeDueSubscriptions(d(2026, 12, 3));

    REQUIRE(added.has_value());
    CHECK(*added == 0);
    CHECK(model.expenses().isEmpty());
}

TEST_CASE("model rules chargeDueSubscriptions returns zero with no subscriptions") {
    BudgetModel model;
    const std::optional<int> added = model.chargeDueSubscriptions(d(2026, 12, 3));
    REQUIRE(added.has_value());
    CHECK(*added == 0);
}

TEST_CASE("model rules chargeDueSubscriptions stops with nothing and the reason at the first failure") {
    BudgetModel model;
    // Spending already sits 7 cents under the qint64 limit, so the first charge (15.49) cannot fit.
    QString setupError;
    REQUIRE_MESSAGE(model.addExpense(QStringLiteral("92233720368547758.00"), d(2026, 8, 1), &setupError),
                    setupError.toStdString());
    add(model, sub(QStringLiteral("Netflix"), 1549, 5, d(2026, 9, 1)));
    add(model, sub(QStringLiteral("Spotify"), 1549, 5, d(2026, 9, 1)));

    QString error;
    const std::optional<int> added = model.chargeDueSubscriptions(d(2026, 12, 3), &error);

    CHECK_FALSE(added.has_value());
    CHECK(error == QStringLiteral("Total spending is too large."));
    // It stopped: nothing was charged, and the subscription after the failing one was never tried.
    CHECK(model.expenses().size() == 1);
    CHECK(model.subscriptions().at(0).lastChargedMonth == d(2026, 9, 1));
    CHECK(model.subscriptions().at(1).lastChargedMonth == d(2026, 9, 1));
}
