// Subscriptions through the Controller: starting one from an expense, posting due charges,
// the card on the Budgets tab, the sheet's form and refusals, cancelling, and Home's Upcoming
// list. Built from docs/plans/subscriptions.md "Rulings", "Interfaces" and Review Focus 2 and 3.
// Every case passes a fixed `today` (never QDate::currentDate()). 2026-12-03 is a Thursday, so
// Dec 5 is a Saturday; weekday text is computed with QLocale rather than typed by hand.
// A BudgetStore holds a lock on its file, so the reopen cases end the first session's scope
// (store and controller) before the next one loads the same file.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "Subscriptions.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>

using namespace persistence_test;

namespace {
const QDate kDec3(2026, 12, 3);
const QDate kDec5(2026, 12, 5);
const QDate kDec10(2026, 12, 10);
const QDate kDec1(2026, 12, 1);
const QDate kDec31(2026, 12, 31);
const QDate kNov1(2026, 11, 1);
const QDate kSep1(2026, 9, 1);

QString S(const char *text) { return QString::fromUtf8(text); }
QDate d(int year, int month, int day) { return QDate(year, month, day); }

// "Sat, Dec 5": the weekday text the plan's messages and rows use.
QString dayText(const QDate &date) {
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(date, QStringLiteral("ddd, MMM d"));
}

Subscription sub(const char *name, qint64 cents, const char *category, int day, const QDate &lastMonth) {
    Subscription s;
    s.name = S(name);
    s.amountCents = cents;
    s.category = S(category);
    s.billingDay = day;
    s.lastChargedMonth = lastMonth;
    return s;
}

SubscriptionEntry entry(const char *name, const char *amount, const char *category, const char *day,
                        int editing = -1) {
    SubscriptionEntry e;
    e.editing = editing;
    e.name = S(name);
    e.amountText = S(amount);
    e.category = S(category);
    e.billingDayText = S(day);
    return e;
}

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Wired() { controller.setDisplay(&display); }

    void add(const Subscription &s) {
        QString error;
        REQUIRE_MESSAGE(model.addSubscription(s, &error), error.toStdString());
        display = FakeDisplay();
    }
    // Monthly money and a Rent bill, and Groceries at $100.00 for December with $92.00 spent:
    // a $20.40 Groceries expense takes it over and asks.
    void groceriesNearTheEdge() {
        IncomePlan plan;
        plan.monthlyMoneyCents = 150000;
        plan.bills.append({S("Rent"), 50000});
        REQUIRE(model.setIncomePlan(plan));
        REQUIRE(model.addBudget({S("Groceries"), 10000, kDec1, kDec31}));
        REQUIRE(model.addExpense(S("92.00"), kDec5, S("Groceries")));
        display = FakeDisplay();
    }
    QString lastMessage() const { return display.messages.empty() ? QString() : display.messages.back().first; }
    bool lastWasError() const { return !display.messages.empty() && display.messages.back().second; }
    qsizetype expenseCount() const { return model.expenses().size(); }
    qsizetype subCount() const { return model.subscriptions().size(); }
};

// A saved file plus the store, model and controller on it. Ending its scope releases the file.
struct Session {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Session(const QString &path, const QDate &today) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(today));
    }
};

// Every expense as "name|date|cents|category", in saved order.
QStringList snapshot(const BudgetModel &model) {
    QStringList rows;
    for (const Expense &e : model.expenses())
        rows << QStringLiteral("%1|%2|%3|%4").arg(e.name, e.date.toString(Qt::ISODate), e.amountCents.toString(), e.category);
    return rows;
}

// The dates of every expense with this name, in saved order.
QVector<QDate> datesOf(const BudgetModel &model, const char *name) {
    QVector<QDate> dates;
    for (const Expense &e : model.expenses())
        if (e.name == S(name)) dates.append(e.date);
    return dates;
}

// The row number the screen shows for an expense, or -1.
int shownRowOf(const BudgetController &controller, const char *name, const QDate &date) {
    for (const TransactionMonth &month : controller.transactionsScreen().months)
        for (const TransactionRow &row : month.rows)
            if (row.name == S(name) && row.dateValue == date) return row.shownRow;
    return -1;
}

const SubscriptionRow *rowNamed(const SubscriptionsScreen &screen, const char *name) {
    for (const SubscriptionRow &row : screen.rows)
        if (row.name == S(name)) return &row;
    return nullptr;
}
}  // namespace

// ---- addRepeatingExpense --------------------------------------------------------------

TEST_CASE("repeating an expense saves the expense and a subscription from its name, amount, category and day") {
    Wired w;
    REQUIRE(w.controller.addRepeatingExpense(S("15.49"), d(2026, 12, 3), S("Subscriptions"), {}, S("Netflix"), kDec3));

    REQUIRE(w.expenseCount() == 1);
    CHECK(w.model.expenses().at(0).name == S("Netflix"));
    CHECK(w.model.expenses().at(0).date == d(2026, 12, 3));
    CHECK(w.model.expenses().at(0).amountCents == 1549);
    REQUIRE(w.subCount() == 1);
    const Subscription &s = w.model.subscriptions().at(0);
    CHECK(s.name == S("Netflix"));
    CHECK(s.amountCents == 1549);
    CHECK(s.category == S("Subscriptions"));
    CHECK(s.billingDay == 3);
    CHECK(s.lastChargedMonth == kDec1);
}

TEST_CASE("repeating an expense takes its billing day and month from the expense's date, not from today") {
    Wired w;
    REQUIRE(w.controller.addRepeatingExpense(S("15.49"), d(2026, 12, 20), S("Subscriptions"), {}, S("Netflix"), kDec3));

    REQUIRE(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).billingDay == 20);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kDec1);  // a future date charges next in the month after
    CHECK(w.expenseCount() == 1);
}

TEST_CASE("repeating an expense says the expense is saved and now repeats every month") {
    Wired w;
    REQUIRE(w.controller.addRepeatingExpense(S("15.49"), kDec3, S("Subscriptions"), {}, S("Netflix"), kDec3));
    CHECK(w.lastMessage() == S("Expense saved. Netflix now repeats every month."));
    CHECK_FALSE(w.lastWasError());
}

TEST_CASE("repeating an expense with no name is refused with the plan's text and saves nothing") {
    Wired w;
    SUBCASE("empty name") {
        CHECK_FALSE(w.controller.addRepeatingExpense(S("15.49"), kDec3, S("Subscriptions"), {}, QString(), kDec3));
    }
    SUBCASE("spaces only") {
        CHECK_FALSE(w.controller.addRepeatingExpense(S("15.49"), kDec3, S("Subscriptions"), {}, S("   "), kDec3));
    }
    CHECK(w.lastMessage() == S("Name the expense to repeat it every month."));
    CHECK(w.lastWasError());
    CHECK(w.expenseCount() == 0);
    CHECK(w.subCount() == 0);
}

TEST_CASE("repeating an expense with a fraction of a cent is refused and saves nothing") {
    Wired w;
    CHECK_FALSE(w.controller.addRepeatingExpense(S("12.345"), kDec3, S("Subscriptions"), {}, S("Netflix"), kDec3));
    CHECK(w.lastWasError());
    CHECK(w.expenseCount() == 0);
    CHECK(w.subCount() == 0);
}

TEST_CASE("repeating a backdated expense also posts every month since, once each, in the same save") {
    Wired w;
    REQUIRE(w.controller.addRepeatingExpense(S("15.49"), d(2026, 9, 15), S("Subscriptions"), {}, S("Netflix"), kDec3));

    CHECK(w.expenseCount() == 3);
    const QVector<QDate> expected = {d(2026, 9, 15), d(2026, 10, 15), d(2026, 11, 15)};
    CHECK(datesOf(w.model, "Netflix") == expected);
    for (const Expense &e : w.model.expenses()) CHECK(e.amountCents == 1549);
    REQUIRE(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("repeating an expense that takes a budget over asks first and saves neither part yet") {
    Wired w;
    w.groceriesNearTheEdge();

    CHECK_FALSE(w.controller.addRepeatingExpense(S("20.40"), kDec10, S("Groceries"), {}, S("Spotify"), kDec10));

    CHECK(w.display.decisions.size() == 1);
    CHECK(w.expenseCount() == 1);
    CHECK(w.subCount() == 0);
}

TEST_CASE("answering the over-budget question saves the expense and the subscription together") {
    Wired w;
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addRepeatingExpense(S("20.40"), kDec10, S("Groceries"), {}, S("Spotify"), kDec10));

    SUBCASE("Left (Leave it over)") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Left));
    }
    SUBCASE("Right (Raise Groceries)") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    }

    CHECK(w.expenseCount() == 2);
    REQUIRE(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).name == S("Spotify"));
    CHECK(w.model.subscriptions().at(0).amountCents == 2040);
    CHECK(w.model.subscriptions().at(0).billingDay == 10);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kDec1);
}

TEST_CASE("dismissing the over-budget question saves neither the expense nor the subscription") {
    Wired w;
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addRepeatingExpense(S("20.40"), kDec10, S("Groceries"), {}, S("Spotify"), kDec10));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));

    CHECK(w.expenseCount() == 1);
    CHECK(w.subCount() == 0);
}

// ---- postDueSubscriptions -------------------------------------------------------------

TEST_CASE("posting catches up each missed month once, on its own date, with the subscription's details") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kSep1));

    CHECK(w.controller.postDueSubscriptions(kDec3) == 2);

    REQUIRE(w.expenseCount() == 2);
    const QVector<QDate> expected = {d(2026, 10, 5), d(2026, 11, 5)};
    CHECK(datesOf(w.model, "Netflix") == expected);
    for (const Expense &e : w.model.expenses()) {
        CHECK(e.amountCents == 1549);
        CHECK(e.category == S("Subscriptions"));
        CHECK(e.name == S("Netflix"));
        CHECK(e.tags.isEmpty());
        CHECK(e.note.isEmpty());
    }
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("posting on the billing day itself includes that day's charge") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 3, kSep1));

    CHECK(w.controller.postDueSubscriptions(kDec3) == 3);

    const QVector<QDate> expected = {d(2026, 10, 3), d(2026, 11, 3), d(2026, 12, 3)};
    CHECK(datesOf(w.model, "Netflix") == expected);
}

TEST_CASE("posting with nothing due adds nothing, returns 0, and shows no message") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));  // Dec 5 is after Dec 3

    CHECK(w.controller.postDueSubscriptions(kDec3) == 0);

    CHECK(w.expenseCount() == 0);
    CHECK(w.display.messages.empty());
}

TEST_CASE("one posted charge says which charge and on what date") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));

    REQUIRE(w.controller.postDueSubscriptions(d(2026, 12, 6)) == 1);

    CHECK(w.lastMessage() == QStringLiteral("Added your Netflix charge for %1.").arg(dayText(kDec5)));
    CHECK_FALSE(w.lastWasError());
}

TEST_CASE("several posted charges are counted in one message") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kSep1));

    REQUIRE(w.controller.postDueSubscriptions(kDec3) == 2);

    CHECK(w.lastMessage() == S("Added 2 subscription charges."));
    CHECK_FALSE(w.lastWasError());
}

TEST_CASE("posting never asks the over-budget question, even when a charge takes a budget over") {
    Wired w;
    w.groceriesNearTheEdge();
    REQUIRE(w.model.addBudget({S("Subscriptions"), 1000, kDec1, kDec31}));
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));  // $15.49 against a $10.00 budget

    CHECK(w.controller.postDueSubscriptions(kDec3) == 1);

    CHECK(w.display.decisions.empty());
    CHECK(w.expenseCount() == 2);  // the $92.00 Groceries expense and the charge
    CHECK(w.model.expenses().back().date == d(2026, 12, 2));
}

TEST_CASE("posting does nothing while a decision is waiting, and the waiting change still saves after") {
    Wired w;
    w.groceriesNearTheEdge();
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));
    REQUIRE(w.display.decisions.size() == 1);

    CHECK(w.controller.postDueSubscriptions(kDec10) == 0);

    CHECK(w.expenseCount() == 1);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kNov1);
    CHECK(w.controller.resolveDecision(DecisionChoice::Left));  // the saved model did not go stale
    CHECK(w.expenseCount() == 2);
    // The next trigger posts.
    CHECK(w.controller.postDueSubscriptions(kDec10) == 1);
    CHECK(w.expenseCount() == 3);
}

TEST_CASE("a charge raises the month's spending exactly like a hand-logged expense") {
    Wired posted;
    posted.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));
    REQUIRE(posted.controller.postDueSubscriptions(kDec3) == 1);

    Wired byHand;
    REQUIRE(byHand.model.addExpense(S("15.49"), d(2026, 12, 2), S("Subscriptions")));

    const BudgetMonthScreen charged = posted.controller.budgetMonthScreen(2026, 12, kDec3);
    const BudgetMonthScreen logged = byHand.controller.budgetMonthScreen(2026, 12, kDec3);
    CHECK(charged.spent == S("$15.49"));
    CHECK(charged.spent == logged.spent);
}

// ---- Idempotency (Review Focus 2) -----------------------------------------------------

TEST_CASE("idempotent: posting twice the same day adds nothing the second time") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kSep1));
    REQUIRE(w.controller.postDueSubscriptions(kDec3) == 2);
    const QStringList afterFirst = snapshot(w.model);

    CHECK(w.controller.postDueSubscriptions(kDec3) == 0);

    CHECK(snapshot(w.model) == afterFirst);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
}

TEST_CASE("idempotent: closing and reopening the app the same day posts nothing more") {
    TempDir tmp;
    QStringList firstRows;
    {
        Session first(tmp.path(), kDec3);
        REQUIRE(first.controller.addRepeatingExpense(S("15.49"), d(2026, 9, 15), S("Subscriptions"), {}, S("Netflix"), kDec3));
        REQUIRE(first.model.expenses().size() == 3);
        firstRows = snapshot(first.model);
    }  // store and controller released here, before the file is opened again
    {
        Session second(tmp.path(), kDec3);
        CHECK(second.model.expenses().size() == 3);
        CHECK(snapshot(second.model) == firstRows);
        REQUIRE(second.model.subscriptions().size() == 1);
        CHECK(second.model.subscriptions().at(0).lastChargedMonth == d(2026, 11, 1));
        CHECK(second.controller.postDueSubscriptions(kDec3) == 0);  // and the other triggers add nothing
    }
    const BudgetModel onDisk = reopen(tmp.path());
    CHECK(snapshot(onDisk) == firstRows);
    CHECK(onDisk.subscriptions().size() == 1);
}

TEST_CASE("idempotent: a deleted charge is not posted again") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));
    REQUIRE(w.controller.postDueSubscriptions(kDec3) == 1);
    REQUIRE(w.expenseCount() == 1);

    REQUIRE(w.controller.requestDeleteExpense(0));
    REQUIRE(w.controller.resolveDelete(DeleteChoice::Delete));
    REQUIRE(w.expenseCount() == 0);

    CHECK(w.controller.postDueSubscriptions(kDec3) == 0);
    CHECK(w.controller.postDueSubscriptions(d(2026, 12, 4)) == 0);
    CHECK(w.controller.postDueSubscriptions(d(2026, 12, 31)) == 0);
    CHECK(w.expenseCount() == 0);
    // The next month still charges.
    CHECK(w.controller.postDueSubscriptions(d(2027, 1, 2)) == 1);
    CHECK(w.expenseCount() == 1);
}

TEST_CASE("loading posts every charge that came due while the app was closed, once") {
    TempDir tmp;
    {
        Session first(tmp.path(), d(2026, 9, 20));
        REQUIRE(first.controller.addRepeatingExpense(S("15.49"), d(2026, 9, 15), S("Subscriptions"), {}, S("Netflix"), d(2026, 9, 20)));
        REQUIRE(first.model.expenses().size() == 1);
    }
    QStringList rows;
    {
        Session later(tmp.path(), kDec3);
        CHECK(later.model.expenses().size() == 3);
        const QVector<QDate> expected = {d(2026, 9, 15), d(2026, 10, 15), d(2026, 11, 15)};
        CHECK(datesOf(later.model, "Netflix") == expected);
        rows = snapshot(later.model);
    }
    CHECK(snapshot(reopen(tmp.path())) == rows);
}

// ---- saveSubscription -----------------------------------------------------------------

TEST_CASE("adding a subscription with a day after today posts nothing and charges this month") {
    Wired w;
    REQUIRE(w.controller.saveSubscription(entry("Netflix", "15.49", "Subscriptions", "5"), kDec3));

    CHECK(w.expenseCount() == 0);
    REQUIRE(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kNov1);
    CHECK(w.model.subscriptions().at(0).billingDay == 5);
    CHECK(w.lastMessage() == S("Netflix added."));
    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);
    REQUIRE(screen.rows.size() == 1);
    CHECK(screen.rows.at(0).nextCharge == QStringLiteral("Next charge %1").arg(dayText(kDec5)));
}

TEST_CASE("adding a subscription whose day is today posts today's charge in the same save") {
    Wired w;
    REQUIRE(w.controller.saveSubscription(entry("Netflix", "15.49", "Subscriptions", "3"), kDec3));

    REQUIRE(w.expenseCount() == 1);
    CHECK(w.model.expenses().at(0).date == kDec3);
    CHECK(w.model.expenses().at(0).name == S("Netflix"));
    CHECK(w.model.expenses().at(0).amountCents == 1549);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kDec1);
}

TEST_CASE("adding a subscription whose day already passed this month starts next month") {
    Wired w;
    REQUIRE(w.controller.saveSubscription(entry("Netflix", "15.49", "Subscriptions", "1"), kDec3));

    CHECK(w.expenseCount() == 0);  // a past date this month isn't assumed paid
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kDec1);
    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);
    REQUIRE(screen.rows.size() == 1);
    CHECK(screen.rows.at(0).nextCharge == QStringLiteral("Next charge %1").arg(dayText(d(2027, 1, 1))));
}

TEST_CASE("editing a subscription changes its name, amount and day and keeps the last charged month") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 3, kDec1));
    REQUIRE(w.model.addExpense(S("15.49"), kDec3, S("Subscriptions"), {}, S("Netflix"), QString()));

    REQUIRE(w.controller.saveSubscription(entry("Netflix Premium", "19.99", "Subscriptions", "10", 0), kDec3));

    CHECK(w.expenseCount() == 1);  // no second December charge
    REQUIRE(w.subCount() == 1);
    const Subscription &s = w.model.subscriptions().at(0);
    CHECK(s.name == S("Netflix Premium"));
    CHECK(s.amountCents == 1999);
    CHECK(s.billingDay == 10);
    CHECK(s.lastChargedMonth == kDec1);
    CHECK(w.lastMessage() == S("Netflix Premium updated."));
}

TEST_CASE("adding a subscription whose day is today says today's charge is in Expenses") {
    Wired w;
    REQUIRE(w.controller.saveSubscription(entry("Netflix", "15.49", "Subscriptions", "3"), kDec3));

    CHECK(w.lastMessage() == S("Netflix added. Today's $15.49 charge is in Expenses."));
    CHECK_FALSE(w.lastWasError());
}

TEST_CASE("idempotent: editing a subscription so a charge is due posts it in the same save, once") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 25, kNov1));  // last charged in November, due Dec 25

    REQUIRE(w.controller.saveSubscription(entry("Netflix Premium", "19.99", "Subscriptions", "5", 0), kDec10));

    REQUIRE(w.expenseCount() == 1);
    CHECK(w.model.expenses().at(0).date == kDec5);
    CHECK(w.model.expenses().at(0).name == S("Netflix Premium"));
    CHECK(w.model.expenses().at(0).amountCents == 1999);
    REQUIRE(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).lastChargedMonth == kDec1);
    const QStringList afterEdit = snapshot(w.model);

    CHECK(w.controller.postDueSubscriptions(kDec10) == 0);

    CHECK(snapshot(w.model) == afterEdit);
}

TEST_CASE("saving a subscription is refused with the plan's text for each bad input, and changes nothing") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));
    const char *expected = nullptr;

    SUBCASE("no name") {
        CHECK_FALSE(w.controller.saveSubscription(entry("  ", "5.00", "Subscriptions", "5"), kDec3));
        expected = "Give the subscription a name.";
    }
    SUBCASE("a name over 60 characters") {
        const QString longName(61, QLatin1Char('a'));
        CHECK_FALSE(w.controller.saveSubscription(entry(longName.toUtf8().constData(), "5.00", "Subscriptions", "5"), kDec3));
        expected = "A name cannot be longer than 60 characters.";
    }
    SUBCASE("an amount of zero") {
        CHECK_FALSE(w.controller.saveSubscription(entry("Spotify", "0", "Subscriptions", "5"), kDec3));
        expected = "Enter an amount more than $0.00.";
    }
    SUBCASE("a day of 32") {
        CHECK_FALSE(w.controller.saveSubscription(entry("Spotify", "5.00", "Subscriptions", "32"), kDec3));
        expected = "Pick a day from 1 to 31.";
    }
    SUBCASE("a day of 0") {
        CHECK_FALSE(w.controller.saveSubscription(entry("Spotify", "5.00", "Subscriptions", "0"), kDec3));
        expected = "Pick a day from 1 to 31.";
    }
    SUBCASE("a name already used, ignoring case") {
        CHECK_FALSE(w.controller.saveSubscription(entry("Netflix", "5.00", "Subscriptions", "5"), kDec3));
        expected = "You already have a subscription called Netflix.";
    }
    SUBCASE("a fraction of a cent") {
        CHECK_FALSE(w.controller.saveSubscription(entry("Spotify", "12.345", "Subscriptions", "5"), kDec3));
    }

    CHECK(w.lastWasError());
    if (expected) CHECK(w.lastMessage() == S(expected));
    CHECK(w.subCount() == 1);
    CHECK(w.model.subscriptions().at(0).name == S("Netflix"));
    CHECK(w.expenseCount() == 0);
}

// ---- subscriptionsScreen and subscriptionForm -----------------------------------------

TEST_CASE("the card lists subscriptions by next charge, then name, with the amount and category") {
    Wired w;
    w.add(sub("Spotify", 1199, "Subscriptions", 20, kNov1));
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));
    w.add(sub("Apple", 999, "", 5, kNov1));

    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);

    REQUIRE(screen.rows.size() == 3);
    CHECK(screen.rows.at(0).name == S("Apple"));  // Dec 5, A before N
    CHECK(screen.rows.at(1).name == S("Netflix"));
    CHECK(screen.rows.at(2).name == S("Spotify"));  // Dec 20
    CHECK(screen.rows.at(1).amount == S("$15.49"));
    CHECK(screen.rows.at(1).category == S("Subscriptions"));
    CHECK(screen.rows.at(0).category == S("Uncategorized"));
}

TEST_CASE("the next charge reads today, tomorrow, or a weekday and date, and shows today when posting is behind") {
    Wired w;
    w.add(sub("Today", 500, "Subscriptions", 3, kNov1));
    w.add(sub("Tomorrow", 500, "Subscriptions", 4, kNov1));
    w.add(sub("Later", 500, "Subscriptions", 5, kNov1));
    w.add(sub("Behind", 500, "Subscriptions", 1, d(2026, 10, 1)));  // next charge Nov 1, before today

    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);

    REQUIRE(rowNamed(screen, "Today"));
    CHECK(rowNamed(screen, "Today")->nextCharge == S("Next charge today"));
    CHECK(rowNamed(screen, "Tomorrow")->nextCharge == S("Next charge tomorrow"));
    CHECK(rowNamed(screen, "Later")->nextCharge == QStringLiteral("Next charge %1").arg(dayText(kDec5)));
    CHECK(rowNamed(screen, "Behind")->nextCharge == S("Next charge today"));
}

TEST_CASE("the card totals what the subscriptions cost a month and a year") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));
    w.add(sub("Spotify", 1199, "Subscriptions", 9, kNov1));

    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);

    CHECK(screen.monthlyTotal == S("$27.48 a month"));
    CHECK(screen.yearlyTotal == S("$329.76 a year"));
}

TEST_CASE("the card has no rows and empty totals without subscriptions") {
    Wired w;
    const SubscriptionsScreen screen = w.controller.subscriptionsScreen(kDec3);
    CHECK(screen.rows.isEmpty());
    CHECK(screen.monthlyTotal.isEmpty());
    CHECK(screen.yearlyTotal.isEmpty());
}

TEST_CASE("the edit form shows the amount and day as plain text, in the card's row order") {
    Wired w;
    w.add(sub("Spotify", 1199, "Subscriptions", 20, kNov1));
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));

    const std::optional<SubscriptionForm> first = w.controller.subscriptionForm(0);
    const std::optional<SubscriptionForm> second = w.controller.subscriptionForm(1);

    REQUIRE(first);
    CHECK(first->name == S("Netflix"));
    CHECK(first->amount == S("15.49"));
    CHECK(first->billingDay == S("5"));
    CHECK(first->category == S("Subscriptions"));
    REQUIRE(second);
    CHECK(second->name == S("Spotify"));
    CHECK(second->amount == S("11.99"));
    CHECK(second->billingDay == S("20"));
}

// ---- Cancelling -----------------------------------------------------------------------

TEST_CASE("cancelling a subscription removes it, keeps every past expense, and stops later charges") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kSep1));
    REQUIRE(w.controller.postDueSubscriptions(kDec3) == 3);
    const QStringList pastCharges = snapshot(w.model);

    REQUIRE(w.controller.cancelSubscription(0));

    CHECK(w.subCount() == 0);
    CHECK(snapshot(w.model) == pastCharges);
    CHECK(w.lastMessage() == S("Netflix cancelled. Past charges stay in Expenses."));
    CHECK_FALSE(w.lastWasError());
    CHECK(w.controller.postDueSubscriptions(d(2027, 2, 10)) == 0);
    CHECK(snapshot(w.model) == pastCharges);
}

TEST_CASE("a charge's expense detail names its subscription, ignoring case, and other expenses do not") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));
    REQUIRE(w.model.addExpense(S("15.49"), d(2026, 12, 2), S("Subscriptions"), {}, S("netflix"), QString()));
    REQUIRE(w.model.addExpense(S("4.00"), d(2026, 12, 1), S("Food"), {}, S("Coffee"), QString()));
    REQUIRE(w.model.addExpense(S("3.00"), d(2026, 12, 1), S("Food")));  // no name at all

    const int chargeRow = shownRowOf(w.controller, "netflix", d(2026, 12, 2));
    const int coffeeRow = shownRowOf(w.controller, "Coffee", d(2026, 12, 1));
    REQUIRE(chargeRow >= 0);
    REQUIRE(coffeeRow >= 0);

    const std::optional<ExpenseForm> charge = w.controller.expenseForm(chargeRow);
    const std::optional<ExpenseForm> coffee = w.controller.expenseForm(coffeeRow);
    REQUIRE(charge);
    REQUIRE(coffee);
    CHECK(charge->subscriptionName == S("Netflix"));
    CHECK(coffee->subscriptionName.isEmpty());
}

TEST_CASE("cancelling from a charge's expense detail removes the subscription and the offer") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 2, kNov1));
    REQUIRE(w.controller.postDueSubscriptions(kDec3) == 1);
    const int row = shownRowOf(w.controller, "Netflix", d(2026, 12, 2));
    REQUIRE(row >= 0);

    REQUIRE(w.controller.cancelSubscriptionForExpense(row));

    CHECK(w.subCount() == 0);
    CHECK(w.expenseCount() == 1);
    CHECK(w.lastMessage() == S("Netflix cancelled. Past charges stay in Expenses."));
    const std::optional<ExpenseForm> after = w.controller.expenseForm(shownRowOf(w.controller, "Netflix", d(2026, 12, 2)));
    REQUIRE(after);
    CHECK(after->subscriptionName.isEmpty());
    CHECK(w.controller.postDueSubscriptions(d(2027, 1, 5)) == 0);
}

// ---- Home's Upcoming list -------------------------------------------------------------

TEST_CASE("Home lists subscription charges due within the window beside bills, sorted by date") {
    Wired w;
    IncomePlan plan;
    plan.monthlyMoneyCents = 150000;
    plan.bills.append({S("Rent"), 50000, 10});
    REQUIRE(w.model.setIncomePlan(plan));
    w.add(sub("Gym", 3000, "Health", 12, kNov1));
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));

    const HomeScreen home = w.controller.homeScreen(kDec3);

    REQUIRE(home.upcoming.size() == 3);
    CHECK(home.upcoming.at(0).name == S("Netflix"));  // Dec 5
    CHECK(home.upcoming.at(0).subscription);
    CHECK(home.upcoming.at(0).amount == S("$15.49"));
    CHECK(home.upcoming.at(0).due == QStringLiteral("Due %1").arg(dayText(kDec5)));
    CHECK(home.upcoming.at(1).name == S("Rent"));  // Dec 10
    CHECK_FALSE(home.upcoming.at(1).subscription);
    CHECK(home.upcoming.at(2).name == S("Gym"));  // Dec 12
    CHECK(home.upcoming.at(2).subscription);
    CHECK(home.hasSubscriptions);
}

TEST_CASE("Home words a subscription charge due today or tomorrow like a bill") {
    Wired w;
    w.add(sub("Today", 500, "Subscriptions", 3, kNov1));
    w.add(sub("Tomorrow", 700, "Subscriptions", 4, kNov1));

    const HomeScreen home = w.controller.homeScreen(kDec3);

    REQUIRE(home.upcoming.size() == 2);
    CHECK(home.upcoming.at(0).name == S("Today"));
    CHECK(home.upcoming.at(0).due == S("Due today"));
    CHECK(home.upcoming.at(1).name == S("Tomorrow"));
    CHECK(home.upcoming.at(1).due == S("Due tomorrow"));
}

TEST_CASE("Home leaves out a subscription charging beyond the window but still knows it has subscriptions") {
    Wired w;
    w.add(sub("Netflix", 1549, "Subscriptions", 5, kNov1));      // Dec 5: inside
    w.add(sub("Far away", 900, "Subscriptions", 23, kNov1));     // Dec 23: 20 days out
    w.add(sub("Just inside", 900, "Subscriptions", 16, kNov1));  // Dec 16: 13 days out, today counted as day 1

    const HomeScreen home = w.controller.homeScreen(kDec3);

    QStringList names;
    for (const UpcomingBillRow &row : home.upcoming) names << row.name;
    CHECK(names.contains(S("Netflix")));
    CHECK(names.contains(S("Just inside")));
    CHECK_FALSE(names.contains(S("Far away")));
    CHECK(home.hasSubscriptions);
}

TEST_CASE("Home reports no subscriptions when there are none") {
    Wired w;
    const HomeScreen home = w.controller.homeScreen(kDec3);
    CHECK_FALSE(home.hasSubscriptions);
    CHECK(home.upcoming.isEmpty());
}
