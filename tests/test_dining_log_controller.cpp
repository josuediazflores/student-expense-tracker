// Logging dining points from the + button, through the Controller: an expense in the built-in
// "Dining points" category is paid with points (or Dining Plus through the diningPlus argument),
// the balances that follow from the expenses, and the balance update that is an adjustment. Built
// from docs/plans/dining-log.md (rules 1-10, Interfaces, Messages, Dining page recent rows). Every
// case passes explicit dates. 2026-12-03 is a Thursday, so Dec 2 is a Wednesday. Expected numbers
// are worked out by hand in the comment on each case.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DiningPoints.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <memory>
#include <optional>
#include <vector>

using namespace persistence_test;

namespace {
const QString kDot = QString::fromUtf8(" \xC2\xB7 ");
const QDate kToday(2026, 12, 3);

QDate d(int year, int month, int day) { return QDate(year, month, day); }

struct LinkedFake : FakeDisplay {
    void askLinkedDelete(const LinkedDeletePrompt &p) override {
        linked.push_back(p);
        events.push_back('L');
    }
    std::vector<LinkedDeletePrompt> linked;
};

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    LinkedFake display;
    Wired() { controller.setDisplay(&display); }
    QString lastMessage() const { return display.messages.empty() ? QString() : display.messages.back().first; }
    bool lastWasError() const { return !display.messages.empty() && display.messages.back().second; }
};

// A Custom quarter holding Dec 3 (Dec 1 to Feb 28, 90 days) with 2,617.00 starting points.
DiningQuarter customQuarter(qint64 starting = 261700) {
    DiningQuarter q;
    q.name = "Fall 2026";
    q.plan = "Custom";
    q.start = d(2026, 12, 1);
    q.end = d(2027, 2, 28);
    q.startingCents = starting;
    return q;
}

void addQuarter(BudgetModel &model, const DiningQuarter &q = customQuarter()) {
    QString error;
    REQUIRE_MESSAGE(model.addDiningQuarter(q, &error), error.toStdString());
}

void addTopUpEntry(BudgetModel &model, const QDate &date, qint64 cents) {
    DiningEntry e;
    e.wallet = DiningWallet::DiningPlus;
    e.kind = DiningEntryKind::DiningPlusTopUp;
    e.date = date;
    e.cents = cents;
    QString error;
    REQUIRE_MESSAGE(model.addDiningEntry(e, &error), error.toStdString());
}

// The shown row of the expense with this name (the row expenseForm and updateExpense take).
int rowOf(const BudgetController &controller, const QString &name) {
    const TransactionsScreen t = controller.transactionsScreen();
    for (const TransactionMonth &month : t.months)
        for (const TransactionRow &row : month.rows)
            if (row.name == name) return row.shownRow;
    return -1;
}

DiningScreen diningOf(const Wired &w, const QDate &today = kToday) { return w.controller.diningScreen(today); }

// The Dining page's recent row with this title (the first one when several match).
std::optional<DiningEntryRow> recentRow(const DiningScreen &s, const QString &title) {
    for (const DiningEntryRow &r : s.recent)
        if (r.title == title) return r;
    return std::nullopt;
}

// Picking the Dining points category means paid with points; diningPlus picks the Dining Plus wallet.
bool addPoints(Wired &w, const QString &amount, const QString &name, const QDate &date = kToday) {
    return w.controller.addExpense(amount, date, "Dining points", {}, name);
}
bool addPlus(Wired &w, const QString &amount, const QString &name, const QDate &date = kToday) {
    return w.controller.addExpense(amount, date, "Dining points", {}, name, true);
}
}  // namespace

TEST_CASE("Huy's case: re-editing the $100 scu dining expense to Dining points drops 2617.00 to 2517.00") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(w.controller.addExpense("100", kToday, "Groceries", {}, "scu dining"));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.controller.screen().totalSpending == "$100.00");
    const int row = rowOf(w.controller, "scu dining");
    REQUIRE(row >= 0);

    // Groceries to Dining points: the points drop and the money no longer counts as spending.
    REQUIRE(w.controller.updateExpense(row, "100", kToday, "Dining points", {}, "scu dining", "", false));
    CHECK(diningOf(w).pointsLeft == "2,517.00");
    CHECK(w.controller.screen().totalSpending == "$0.00");

    // Back to Groceries: restored exactly.
    REQUIRE(w.controller.updateExpense(row, "100", kToday, "Groceries", {}, "scu dining", "", false));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.controller.screen().totalSpending == "$100.00");

    // A smaller amount in Dining points: 40 points used.
    REQUIRE(w.controller.updateExpense(row, "40", kToday, "Dining points", {}, "scu dining", "", false));
    CHECK(diningOf(w).pointsLeft == "2,577.00");

    // Deleting it gives every point back.
    REQUIRE(w.controller.requestDeleteExpense(row));
    REQUIRE(w.controller.resolveDelete(DeleteChoice::Delete));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.model.expenses().isEmpty());
}

TEST_CASE("a Groceries expense edited to Dining points lowers points and back to Groceries restores them") {
    // 30.00 on Dec 2: Groceries leaves 2,617.00; Dining points makes it 2,587.00.
    Wired w;
    addQuarter(w.model);
    REQUIRE(w.controller.addExpense("30", d(2026, 12, 2), "Groceries", {}, "Trader"));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    const int row = rowOf(w.controller, "Trader");

    REQUIRE(w.controller.updateExpense(row, "30", d(2026, 12, 2), "Dining points", {}, "Trader", "", false));
    CHECK(diningOf(w).pointsLeft == "2,587.00");
    CHECK(w.controller.screen().totalSpending == "$0.00");
    REQUIRE(w.controller.expenseForm(row).has_value());
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::DiningPoints);

    REQUIRE(w.controller.updateExpense(row, "30", d(2026, 12, 2), "Groceries", {}, "Trader", "", false));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.controller.screen().totalSpending == "$30.00");
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::Card);
}

TEST_CASE("a Dining points expense with no quarter saves with Expense saved and moves no balance") {
    Wired w;
    CHECK(addPoints(w, "12.50", "Benson"));
    CHECK(w.lastMessage() == "Expense saved.");
    CHECK_FALSE(w.lastWasError());
    CHECK(w.model.expenses().size() == 1);
    CHECK(w.model.diningEntries().isEmpty());
    CHECK_FALSE(diningOf(w).hasQuarter);
}

TEST_CASE("a Dining points expense dated outside the quarter saves and moves no balance the day before and after") {
    Wired w;
    addQuarter(w.model);
    for (const QDate &outside : {d(2026, 11, 30), d(2027, 3, 1)}) {
        CAPTURE(outside);
        CHECK(addPoints(w, "12.50", "Benson", outside));
        CHECK(w.lastMessage() == "Expense saved.");
        CHECK_FALSE(w.lastWasError());
        CHECK(diningOf(w).pointsLeft == "2,617.00");
    }
    CHECK(w.model.expenses().size() == 2);

    // The first and last day of the quarter do move it.
    CHECK(addPoints(w, "12.50", "Benson", d(2026, 12, 1)));
    CHECK(w.lastMessage() == "Expense saved. 2,604.50 points left.");
    CHECK(addPoints(w, "12.50", "Benson", d(2027, 2, 28)));
    CHECK(w.model.expenses().size() == 4);
}

TEST_CASE("a Dining points expense outside every quarter stays out of spending, budgets and Home") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(w.controller.createBudget("Dining points", "100.00", d(2026, 11, 1), d(2027, 3, 31)));
    const BudgetScreen before = w.controller.screen();
    const HomeScreen homeBefore = w.controller.homeScreen(kToday);
    w.display.decisions.clear();

    REQUIRE(addPoints(w, "150", "Benson", d(2026, 11, 30)));
    REQUIRE(addPoints(w, "150", "Benson", d(2027, 3, 1)));
    CHECK(w.display.decisions.empty());

    const BudgetScreen after = w.controller.screen();
    CHECK(after.totalSpending == "$0.00");
    CHECK(after.totalSpending == before.totalSpending);
    CHECK(after.remaining == before.remaining);
    REQUIRE(after.budgets.size() == 1);
    CHECK(after.budgets.at(0).spent == before.budgets.at(0).spent);
    CHECK_FALSE(after.budgets.at(0).overBudget);
    const HomeScreen home = w.controller.homeScreen(kToday);
    CHECK(home.heroAmount == homeBefore.heroAmount);
    CHECK(home.weeks.total == homeBefore.weeks.total);
}

TEST_CASE("moving a Dining points expense outside the quarter saves and gives its points back") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "12.50", "Benson", d(2026, 12, 2)));
    CHECK(diningOf(w).pointsLeft == "2,604.50");
    const int row = rowOf(w.controller, "Benson");

    REQUIRE(w.controller.updateExpense(row, "12.50", d(2027, 3, 1), "Dining points", {}, "Benson", "", false));
    CHECK(w.lastMessage() == "Expense updated.");
    CHECK_FALSE(w.lastWasError());
    CHECK(w.model.expenses().at(0).date == d(2027, 3, 1));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
}

TEST_CASE("a Dining Plus expense needs no quarter and any date is fine") {
    Wired w;
    addTopUpEntry(w.model, d(2026, 1, 5), 9000);
    CHECK(addPlus(w, "45.00", "Cellar", d(2030, 6, 1)));
    CHECK_FALSE(w.lastWasError());
    CHECK(w.model.expenses().size() == 1);
}

TEST_CASE("hasDiningPlus is false until a Dining Plus top-up or adjustment is saved") {
    Wired none;
    CHECK_FALSE(none.controller.hasDiningPlus());

    // A quarter, a points expense and a Resident update do not count.
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "10", "Benson"));
    REQUIRE(w.controller.updateDiningBalance("2500", kToday, false));
    CHECK_FALSE(w.controller.hasDiningPlus());

    addTopUpEntry(w.model, d(2026, 12, 1), 9000);
    CHECK(w.controller.hasDiningPlus());

    Wired adjusted;
    REQUIRE(adjusted.controller.updateDiningBalance("20.00", kToday, true));
    CHECK(adjusted.controller.hasDiningPlus());

    Wired viaAdd;
    REQUIRE(viaAdd.controller.addDiningPlus("25.00", kToday));
    CHECK(viaAdd.controller.hasDiningPlus());
}

TEST_CASE("adding in Dining points says how many points are left, and editing says updated first") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "100", "scu dining"));
    CHECK(w.lastMessage() == "Expense saved. 2,517.00 points left.");
    CHECK_FALSE(w.lastWasError());

    const int row = rowOf(w.controller, "scu dining");
    REQUIRE(w.controller.updateExpense(row, "40", kToday, "Dining points", {}, "scu dining", "", false));
    CHECK(w.lastMessage() == "Expense updated. 2,577.00 points left.");
}

TEST_CASE("a Groceries expense says plain Expense saved with no points sentence") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(w.controller.addExpense("10", kToday, "Groceries", {}, "Trader"));
    CHECK(w.lastMessage() == "Expense saved.");
    const int row = rowOf(w.controller, "Trader");
    REQUIRE(w.controller.updateExpense(row, "12", kToday, "Groceries", {}, "Trader", "", false));
    CHECK(w.lastMessage() == "Expense updated.");
}

TEST_CASE("the points left in the message is the balance at the end of the expense's date") {
    // A 100.00 expense on Dec 2 and one of 50.00 on Dec 1: saving the Dec 1 one says 2,567.00
    // (only itself is on or before Dec 1), even though today's balance is lower.
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "100", "Later", d(2026, 12, 2)));
    REQUIRE(addPoints(w, "50", "Earlier", d(2026, 12, 1)));
    CHECK(w.lastMessage() == "Expense saved. 2,567.00 points left.");
}

TEST_CASE("adding with Dining Plus says how much is left in Dining Plus") {
    Wired w;
    addTopUpEntry(w.model, d(2026, 12, 1), 9000);
    REQUIRE(addPlus(w, "45.00", "Cellar", kToday));
    CHECK(w.lastMessage() == "Expense saved. 45.00 left in Dining Plus.");
}

TEST_CASE("12.345 is refused in Dining points or Dining Plus, and Groceries keeps it") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 9000);
    CHECK_FALSE(addPoints(w, "12.345", "Benson"));
    CHECK(w.lastMessage() == "Dining points use whole cents, like 12.50.");
    CHECK(w.lastWasError());
    CHECK_FALSE(addPlus(w, "12.345", "Cellar"));
    CHECK(w.lastMessage() == "Dining points use whole cents, like 12.50.");
    CHECK(w.model.expenses().isEmpty());

    REQUIRE(w.controller.addExpense("12.345", kToday, "Groceries", {}, "Cash"));
    CHECK(w.model.expenses().size() == 1);

    // Moving that expense into Dining points hits the same rule.
    const int row = rowOf(w.controller, "Cash");
    CHECK_FALSE(w.controller.updateExpense(row, "12.345", kToday, "Dining points", {}, "Cash", "", false));
    CHECK(w.lastMessage() == "Dining points use whole cents, like 12.50.");
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::Card);
    CHECK(w.model.expenses().at(0).category == "Groceries");
}

TEST_CASE("the overload without diningPlus keeps the expense's current wallet") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPoints(w, "100", "scu dining"));
    REQUIRE(addPlus(w, "30", "Cellar"));

    REQUIRE(w.controller.updateExpense(rowOf(w.controller, "scu dining"), "80", kToday, "Dining points", {}, "scu dining"));
    REQUIRE(w.controller.updateExpense(rowOf(w.controller, "Cellar"), "20", kToday, "Dining points", {}, "Cellar"));
    CHECK(w.controller.expenseForm(rowOf(w.controller, "scu dining"))->paidWith == PaidWith::DiningPoints);
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Cellar"))->paidWith == PaidWith::DiningPlus);
    CHECK(diningOf(w).pointsLeft == "2,537.00");
    CHECK(diningOf(w).diningPlus == "80.00");
}

TEST_CASE("an expense moved from points to Dining Plus changes the balance it comes out of") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPoints(w, "30", "Benson"));
    CHECK(diningOf(w).pointsLeft == "2,587.00");
    CHECK(diningOf(w).diningPlus == "100.00");

    const int row = rowOf(w.controller, "Benson");
    REQUIRE(w.controller.updateExpense(row, "30", kToday, "Dining points", {}, "Benson", "", true));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(diningOf(w).diningPlus == "70.00");
}

TEST_CASE("moving a Dining Plus expense out of Dining points makes it a card expense that counts") {
    Wired w;
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPlus(w, "30", "Cellar"));
    CHECK(diningOf(w).diningPlus == "70.00");
    CHECK(w.controller.screen().totalSpending == "$0.00");

    const int row = rowOf(w.controller, "Cellar");
    REQUIRE(w.controller.updateExpense(row, "30", kToday, "Dining out", {}, "Cellar", "", false));
    CHECK(diningOf(w).diningPlus == "100.00");
    CHECK(w.controller.screen().totalSpending == "$30.00");
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::Card);
}

TEST_CASE("the Dining page lists a points expense with its name, amount and the row that opens it") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 9000);
    REQUIRE(addPoints(w, "12.50", "Benson", d(2026, 12, 2)));
    REQUIRE(addPlus(w, "45.00", "", d(2026, 12, 2)));
    const DiningScreen s = diningOf(w);

    const std::optional<DiningEntryRow> benson = recentRow(s, "Benson");
    REQUIRE(benson.has_value());
    CHECK(benson->amount == "-12.50");
    CHECK(benson->detail == "Wed, Dec 2");
    CHECK(benson->expenseRow == rowOf(w.controller, "Benson"));
    REQUIRE(w.controller.expenseForm(benson->expenseRow).has_value());
    CHECK(w.controller.expenseForm(benson->expenseRow)->paidWith == PaidWith::DiningPoints);
    CHECK(w.controller.expenseForm(benson->expenseRow)->name == "Benson");

    const std::optional<DiningEntryRow> nameless = recentRow(s, "Purchase");
    REQUIRE(nameless.has_value());
    CHECK(nameless->amount == "-45.00");
    CHECK(nameless->detail == "Wed, Dec 2" + kDot + "Dining Plus");
    REQUIRE(w.controller.expenseForm(nameless->expenseRow).has_value());
    CHECK(w.controller.expenseForm(nameless->expenseRow)->paidWith == PaidWith::DiningPlus);

    // The top-up row is not an expense row.
    const std::optional<DiningEntryRow> topUp = recentRow(s, "Dining Plus added");
    REQUIRE(topUp.has_value());
    CHECK(topUp->expenseRow == -1);
    CHECK(topUp->amount == "+90.00");
}

TEST_CASE("your pace and the projection read the points expenses") {
    // 60.00 on Dec 1. Dec 3 is day 3: hidden. Dec 4 is day 4: 6000 / 4 = 15.00 a day.
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "60", "Benson", d(2026, 12, 1)));

    const DiningScreen day3 = diningOf(w, d(2026, 12, 3));
    CHECK(day3.yourPace == "Your pace shows after 3 days.");
    CHECK(day3.projection.isEmpty());

    const DiningScreen day4 = diningOf(w, d(2026, 12, 4));
    CHECK(day4.pointsLeft == "2,557.00");
    CHECK(day4.yourPace == "You're using 15.00 a day");
    CHECK(day4.projection.startsWith("At this pace you'll end with"));
}

TEST_CASE("the Dining Plus balance drops by a Dining Plus expense and the chart follows the points") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPlus(w, "25.00", "Cellar", d(2026, 12, 2)));
    REQUIRE(addPoints(w, "100", "Benson", d(2026, 12, 2)));
    const DiningScreen s = diningOf(w);

    CHECK(s.diningPlus == "75.00");
    CHECK_FALSE(s.diningPlusNegative);
    REQUIRE(s.chart.values.size() == 3);
    CHECK(s.chart.values.at(0) == doctest::Approx(2617.0));
    CHECK(s.chart.values.at(1) == doctest::Approx(2517.0));
    CHECK(s.chart.values.at(2) == doctest::Approx(2517.0));
}

TEST_CASE("an expense larger than the points balance saves and the page shows it negative") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "3000", "Big meal plan"));
    CHECK_FALSE(w.lastWasError());
    const DiningScreen s = diningOf(w);
    CHECK(s.pointsLeft == "-383.00");
    CHECK(s.negative);
    CHECK(w.model.expenses().size() == 1);
}

TEST_CASE("a Dining Plus expense larger than the balance saves and the balance shows negative") {
    // Top-up 10.00, then 20.00 spent: -10.00.
    Wired w;
    addTopUpEntry(w.model, d(2026, 12, 1), 1000);
    REQUIRE(addPlus(w, "20.00", "Cellar"));
    CHECK_FALSE(w.lastWasError());
    addQuarter(w.model);
    const DiningScreen s = diningOf(w);
    CHECK(s.diningPlus == "-10.00");
    CHECK(s.diningPlusNegative);
    CHECK_FALSE(s.negative);
}

TEST_CASE("prepaid expenses never count toward a category budget, Home, Spending or alerts") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 5000);
    REQUIRE(w.controller.createBudget("Dining points", "100.00", d(2026, 12, 1), d(2026, 12, 31)));
    const HomeScreen homeBefore = w.controller.homeScreen(kToday);
    const SpendingScreen spendingBefore = w.controller.spendingScreen(SpendingPeriod::Month, kToday);
    const BudgetScreen screenBefore = w.controller.screen();
    const BudgetMonthScreen monthBefore = w.controller.budgetMonthScreen(2026, 12, kToday);
    w.display.decisions.clear();

    // 150 points is more than the 100.00 budget, but it is prepaid: no question, no alert.
    REQUIRE(addPoints(w, "150", "scu dining"));
    REQUIRE(addPlus(w, "20", "Cellar"));
    CHECK(w.display.decisions.empty());
    CHECK(w.controller.alerts(kToday, 80).isEmpty());

    const BudgetScreen screen = w.controller.screen();
    CHECK(screen.totalSpending == screenBefore.totalSpending);
    CHECK(screen.totalSpending == "$0.00");
    CHECK(screen.remaining == screenBefore.remaining);
    REQUIRE(screen.budgets.size() == 1);
    CHECK(screen.budgets.at(0).spent == screenBefore.budgets.at(0).spent);
    CHECK(screen.budgets.at(0).balance == screenBefore.budgets.at(0).balance);
    CHECK_FALSE(screen.budgets.at(0).overBudget);
    CHECK(screen.spendingPercent == screenBefore.spendingPercent);

    const std::optional<BudgetDetails> details = w.controller.budgetDetails(0);
    REQUIRE(details.has_value());
    CHECK(details->expenses.isEmpty());
    CHECK(details->totalSpent == "$0.00");
    CHECK_FALSE(details->overBudget);

    const HomeScreen home = w.controller.homeScreen(kToday);
    CHECK(home.heroAmount == homeBefore.heroAmount);
    CHECK(home.weekAmount == homeBefore.weekAmount);
    CHECK(home.weeks.total == homeBefore.weeks.total);
    CHECK(home.pace.spentSoFar == homeBefore.pace.spentSoFar);

    const SpendingScreen spending = w.controller.spendingScreen(SpendingPeriod::Month, kToday);
    CHECK(spending.totalSpent == spendingBefore.totalSpent);
    CHECK(spending.spend == spendingBefore.spend);
    CHECK(spending.breakdownTotal == spendingBefore.breakdownTotal);
    CHECK(spending.slices.size() == spendingBefore.slices.size());
    CHECK(spending.hasSpending == spendingBefore.hasSpending);

    const BudgetMonthScreen month = w.controller.budgetMonthScreen(2026, 12, kToday);
    CHECK(month.spent == monthBefore.spent);
    CHECK(month.leftToSpend == monthBefore.leftToSpend);
}

TEST_CASE("prepaid expenses stay out of the monthly money and quarter money figures") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 5000);
    BudgetPeriodPlan plan;
    plan.kind = BudgetPeriodKind::Quarter;
    plan.quarterMoneyCents = 300000;
    QString error;
    REQUIRE_MESSAGE(w.model.setPeriodPlan(plan, &error), error.toStdString());
    const BudgetMonthScreen before = w.controller.budgetMonthScreen(2026, 12, kToday);
    const BudgetScreen screenBefore = w.controller.screen();

    REQUIRE(addPoints(w, "200", "scu dining"));
    REQUIRE(addPlus(w, "30", "Cellar"));

    const BudgetMonthScreen after = w.controller.budgetMonthScreen(2026, 12, kToday);
    CHECK(after.spent == before.spent);
    CHECK(after.quarterLeft == before.quarterLeft);
    CHECK(after.weekLeft == before.weekLeft);
    CHECK(w.controller.screen().monthSpending == screenBefore.monthSpending);
    CHECK(w.controller.screen().leftThisMonth == screenBefore.leftThisMonth);
}

TEST_CASE("a card Add money top-up still counts as spending next to a points expense") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "100", "scu dining"));
    REQUIRE(w.controller.addDiningPlus("25.00", kToday));
    CHECK(w.controller.screen().totalSpending == "$25.00");
    CHECK(w.controller.spendingScreen(SpendingPeriod::Month, kToday).totalSpent == "$25.00");
    CHECK(w.controller.homeScreen(kToday).weeks.total == "$25.00");
    CHECK(diningOf(w).pointsLeft == "2,517.00");
    CHECK(diningOf(w).diningPlus == "25.00");
}

TEST_CASE("editing the Add money expense keeps it counting in total spending") {
    Wired w;
    REQUIRE(w.controller.addDiningPlus("25.00", kToday));
    CHECK(w.controller.screen().totalSpending == "$25.00");
    const int row = rowOf(w.controller, "Dining Plus");
    REQUIRE(row >= 0);

    // Its tags change, nothing else: it stays a card expense in Dining points that counts.
    REQUIRE(w.controller.updateExpense(row, "25.00", kToday, "Dining points", {"treat"}, "Dining Plus", "", false));
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(w.model.expenses().at(0).tags == QStringList{"treat"});
    CHECK(w.controller.screen().totalSpending == "$25.00");
    CHECK(diningOf(w).diningPlus == "25.00");
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::Card);

    // The six-argument overload keeps it as it is, too.
    REQUIRE(w.controller.updateExpense(row, "25.00", kToday, "Dining points", {"treat", "x"}, "Dining Plus"));
    CHECK(w.model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(w.controller.screen().totalSpending == "$25.00");
}

TEST_CASE("a Dining points expense cannot repeat every month") {
    Wired w;
    addQuarter(w.model);
    CHECK_FALSE(w.controller.addRepeatingExpense("12.50", kToday, "Dining points", {}, "Benson", kToday));
    CHECK(w.lastMessage() == "Dining points expenses can't repeat.");
    CHECK(w.lastWasError());
    CHECK(w.model.expenses().isEmpty());
}

TEST_CASE("Transactions rows show the Dining points category for points and Dining Plus expenses") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 5000);
    REQUIRE(w.controller.addExpense("5", kToday, "Groceries", {}, "Card buy"));
    REQUIRE(addPoints(w, "10", "Points buy"));
    REQUIRE(addPlus(w, "20", "Plus buy"));

    const TransactionsScreen t = w.controller.transactionsScreen();
    int seen = 0;
    for (const TransactionMonth &month : t.months) {
        for (const TransactionRow &row : month.rows) {
            ++seen;
            if (row.name == "Card buy") CHECK(row.category == "Groceries");
            if (row.name == "Points buy") CHECK(row.category == "Dining points");
            if (row.name == "Plus buy") CHECK(row.category == "Dining points");
        }
    }
    CHECK(seen == 3);
}

TEST_CASE("the expense form carries the wallet in paidWith") {
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 5000);
    REQUIRE(addPoints(w, "10", "Points buy"));
    REQUIRE(addPlus(w, "20", "Plus buy"));
    REQUIRE(w.controller.addExpense("5", kToday, "Groceries", {}, "Card buy"));
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Points buy"))->paidWith == PaidWith::DiningPoints);
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Plus buy"))->paidWith == PaidWith::DiningPlus);
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Card buy"))->paidWith == PaidWith::Card);
}

TEST_CASE("updating the Resident balance saves an adjustment that later edits still move") {
    // Opening 1,000.00 (Dec 1 start). 100.00 on Dec 2 -> 900.00. Wallet says 850.00 on Dec 3:
    // adjustment -50.00. Editing the expense to 60.00 -> 940.00 - 50.00 = 890.00.
    Wired w;
    addQuarter(w.model, customQuarter(100000));
    REQUIRE(addPoints(w, "100", "Benson", d(2026, 12, 2)));
    REQUIRE(w.controller.updateDiningBalance("850", kToday, false));
    CHECK(diningOf(w).pointsLeft == "850.00");

    const std::optional<DiningEntryRow> update = recentRow(diningOf(w), "Balance update");
    REQUIRE(update.has_value());
    CHECK(update->amount == "= 850.00");
    CHECK(update->detail == "Thu, Dec 3" + kDot + "50.00 unlogged");
    CHECK(update->expenseRow == -1);

    REQUIRE(w.controller.updateExpense(rowOf(w.controller, "Benson"), "60", d(2026, 12, 2), "Dining points", {}, "Benson", "",
                                       false));
    CHECK(diningOf(w).pointsLeft == "890.00");

    // The row's form shows the balance at the end of its date with the adjustment applied.
    const std::optional<DiningEntryRow> moved = recentRow(diningOf(w), "Balance update");
    REQUIRE(moved.has_value());
    CHECK(moved->amount == "= 890.00");
    const std::optional<DiningEntryForm> form = w.controller.diningEntryForm(moved->row);
    REQUIRE(form.has_value());
    CHECK(form->type == DiningEntryType::BalanceUpdate);
    CHECK_FALSE(form->diningPlus);
    CHECK(form->date == kToday);
    CHECK(form->amount.toDouble() == doctest::Approx(890.0));

    // Saving a new number recomputes the change without the old adjustment: 800 - 940 = -140.
    REQUIRE(w.controller.updateDiningEntry(moved->row, "800.00", kToday, QString(), false));
    CHECK(diningOf(w).pointsLeft == "800.00");
    CHECK(w.model.diningEntries().size() == 1);
}

TEST_CASE("updating the Dining Plus balance saves an adjustment on top of the logged expenses") {
    // Top-up 100.00 on Dec 1, 30.00 spent on Dec 2 -> 70.00. Wallet says 60.00 on Dec 3: -10.00.
    // Editing the expense to 20.00 -> 80.00 - 10.00 = 70.00.
    Wired w;
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPlus(w, "30", "Cellar", d(2026, 12, 2)));
    REQUIRE(w.controller.updateDiningBalance("60", kToday, true));
    CHECK(diningOf(w).diningPlus == "60.00");
    const std::optional<DiningEntryRow> update = recentRow(diningOf(w), "Balance update");
    REQUIRE(update.has_value());
    CHECK(update->amount == "= 60.00");
    CHECK(update->detail == "Thu, Dec 3" + kDot + "Dining Plus");

    REQUIRE(w.controller.updateExpense(rowOf(w.controller, "Cellar"), "20", d(2026, 12, 2), "Dining points", {}, "Cellar", "",
                                       true));
    CHECK(diningOf(w).diningPlus == "70.00");
}

TEST_CASE("a Resident balance update still needs a quarter holding its date") {
    Wired none;
    CHECK_FALSE(none.controller.updateDiningBalance("100.00", kToday, false));
    CHECK(none.lastMessage() == "Set up your quarter first.");

    Wired w;
    addQuarter(w.model);
    CHECK_FALSE(w.controller.updateDiningBalance("100.00", d(2027, 3, 1), false));
    CHECK(w.lastMessage() == "That date is outside your quarter.");
    CHECK(w.model.diningEntries().isEmpty());
}

TEST_CASE("a Dining Plus-paid expense named Dining Plus is not linked to a top-up") {
    // A top-up entry of 25.00 on Dec 2 with no card expense, and a Dining Plus-paid 25.00 expense
    // named Dining Plus in Dining points on the same day: they must not be taken for a pair.
    Wired w;
    addTopUpEntry(w.model, d(2026, 12, 2), 2500);
    REQUIRE(addPlus(w, "25", "Dining Plus", d(2026, 12, 2)));
    w.display.deletions.clear();

    // Deleting the top-up asks the plain question.
    const std::optional<DiningEntryRow> topUp = recentRow(diningOf(w), "Dining Plus added");
    REQUIRE(topUp.has_value());
    CHECK(w.controller.requestDeleteDiningEntry(topUp->row));
    CHECK(w.display.linked.empty());
    REQUIRE(w.display.deletions.size() == 1);
    CHECK(w.controller.resolveDelete(DeleteChoice::Cancel));

    // Editing the top-up leaves the expense alone.
    REQUIRE(w.controller.updateDiningEntry(topUp->row, "40.00", d(2026, 12, 3), QString(), true));
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).amountCents.toString() == "2500");
    CHECK(w.model.expenses().at(0).date == d(2026, 12, 2));

    // Deleting the expense asks the plain question too.
    w.display.deletions.clear();
    CHECK(w.controller.requestDeleteExpense(0));
    CHECK(w.display.linked.empty());
    CHECK(w.display.deletions.size() == 1);
}

TEST_CASE("a purchase row has no entry form and cannot be edited or deleted from the Dining page") {
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "12.50", "Benson", d(2026, 12, 2)));
    const std::optional<DiningEntryRow> purchase = recentRow(diningOf(w), "Benson");
    REQUIRE(purchase.has_value());
    w.display.deletions.clear();

    CHECK_FALSE(w.controller.diningEntryForm(purchase->row).has_value());

    CHECK_FALSE(w.controller.updateDiningEntry(purchase->row, "20.00", kToday, "Benson", false));
    CHECK(w.lastMessage() == "Edit this purchase from its expense.");
    CHECK(w.lastWasError());

    CHECK_FALSE(w.controller.requestDeleteDiningEntry(purchase->row));
    CHECK(w.lastMessage() == "Edit this purchase from its expense.");
    CHECK(w.display.deletions.empty());
    CHECK(w.display.linked.empty());

    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).amountCents.toString() == "1250");
    CHECK(diningOf(w).pointsLeft == "2,604.50");
}

TEST_CASE("a Dining points expense is still there after the file is reopened") {
    TempDir tmp;
    {
        auto store = std::make_unique<BudgetStore>(tmp.path());
        BudgetModel model;
        BudgetController controller(model);
        LinkedFake display;
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
        addQuarter(model);
        REQUIRE(controller.addExpense("100", kToday, "Dining points", {}, "scu dining"));
        REQUIRE(controller.updateDiningBalance("2500", kToday, false));
        controller.setStore(nullptr);
    }
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 1);
    CHECK(reloaded.expenses().at(0).category == "Dining points");
    CHECK(reloaded.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    REQUIRE(reloaded.diningEntries().size() == 1);
    CHECK(reloaded.diningEntries().at(0).kind == DiningEntryKind::Adjustment);
    CHECK(reloaded.diningEntries().at(0).cents == -1700);  // 2,500.00 - 2,517.00 = -17.00
}

TEST_CASE("a rule that changes existing expenses to Dining points makes them points that leave spending") {
    // 30.00 and 20.00 on Dec 2 in Groceries: 2,617.00 points and 60.00 spent with the 10.00 Cellar
    // one. The rule moves the two Trader expenses: 2,617.00 - 50.00 = 2,567.00 points, 10.00 spent.
    Wired w;
    addQuarter(w.model);
    REQUIRE(w.controller.addExpense("30", d(2026, 12, 2), "Groceries", {}, "Trader one"));
    REQUIRE(w.controller.addExpense("20", d(2026, 12, 2), "Groceries", {}, "Trader two"));
    REQUIRE(w.controller.addExpense("10", d(2026, 12, 2), "Groceries", {}, "Cellar"));
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.controller.screen().totalSpending == "$60.00");

    REQUIRE(w.controller.addRule("Trader", "Dining points", true));
    CHECK_FALSE(w.lastWasError());
    CHECK(diningOf(w).pointsLeft == "2,567.00");
    CHECK(w.controller.screen().totalSpending == "$10.00");
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Trader one"))->paidWith == PaidWith::DiningPoints);
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Trader two"))->paidWith == PaidWith::DiningPoints);
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Cellar"))->paidWith == PaidWith::Card);
}

TEST_CASE("a rule that moves a Dining points expense to another category makes it a card expense that counts") {
    // 30.00 in Dining points on Dec 2: 2,587.00 points and 0.00 spent. The rule moves it to
    // Groceries: 2,617.00 points back and 30.00 spent.
    Wired w;
    addQuarter(w.model);
    REQUIRE(addPoints(w, "30", "Trader", d(2026, 12, 2)));
    CHECK(diningOf(w).pointsLeft == "2,587.00");
    CHECK(w.controller.screen().totalSpending == "$0.00");

    REQUIRE(w.controller.addRule("Trader", "Groceries", true));
    CHECK_FALSE(w.lastWasError());
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(w.controller.screen().totalSpending == "$30.00");
    CHECK(w.controller.expenseForm(rowOf(w.controller, "Trader"))->paidWith == PaidWith::Card);
    CHECK(w.model.expenses().at(0).category == "Groceries");
}

// ---- Editing keeps the payment when the category does not change ----------------------------------

TEST_CASE("editing the note of a stored 12.345 Dining points card expense saves and keeps it Card") {
    // A pre-feature file with a 12.345 Meal plan expense: the migration renames it to Dining
    // points and leaves it Card (a fraction of a cent cannot be points). Changing only its note
    // is not a move into points, so the whole cents rule does not apply and it stays Card.
    TempDir tmp;
    REQUIRE(rawExec(tmp.path(), {
        "CREATE TABLE budgets(position INTEGER PRIMARY KEY, category TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, start_date TEXT NOT NULL, end_date TEXT NOT NULL)",
        "CREATE TABLE expenses(position INTEGER PRIMARY KEY, amount_dollars TEXT NOT NULL,"
        " date TEXT NOT NULL, category TEXT NOT NULL DEFAULT '', tags TEXT NOT NULL DEFAULT '[]',"
        " name TEXT NOT NULL DEFAULT '', note TEXT NOT NULL DEFAULT '')",
        "CREATE TABLE category_rules(position INTEGER PRIMARY KEY, match_text TEXT NOT NULL,"
        " category TEXT NOT NULL)",
        "CREATE TABLE app_settings(key TEXT PRIMARY KEY, value TEXT NOT NULL)",
        "CREATE TABLE income_plan(id INTEGER PRIMARY KEY, monthly_income_cents INTEGER)",
        "CREATE TABLE fixed_bills(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, due_day INTEGER)",
        "CREATE TABLE dining_quarters(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " plan TEXT NOT NULL, start_date TEXT NOT NULL, end_date TEXT NOT NULL,"
        " starting_cents INTEGER NOT NULL, carried_cents INTEGER NOT NULL,"
        " set_aside_cents INTEGER NOT NULL)",
        "CREATE TABLE dining_entries(position INTEGER PRIMARY KEY, wallet TEXT NOT NULL,"
        " kind TEXT NOT NULL, entry_date TEXT NOT NULL, cents INTEGER NOT NULL,"
        " place TEXT NOT NULL DEFAULT '')",
        "CREATE TABLE subscriptions(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, category TEXT NOT NULL DEFAULT '',"
        " billing_day INTEGER NOT NULL, last_charged_month TEXT NOT NULL)",
        "INSERT INTO expenses VALUES(0, '12.345', '2026-12-02', 'Meal plan', '[]', 'Late snack', '')",
        "PRAGMA user_version = 4",
    }));
    {
        auto store = std::make_unique<BudgetStore>(tmp.path());
        BudgetModel model;
        BudgetController controller(model);
        LinkedFake display;
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
        REQUIRE(model.expenses().size() == 1);
        REQUIRE(model.expenses().at(0).category == "Dining points");
        REQUIRE(model.expenses().at(0).paidWith == ExpensePayment::Card);
        const QString spendingBefore = controller.screen().totalSpending;
        const int row = rowOf(controller, "Late snack");
        REQUIRE(row >= 0);

        const bool saved = controller.updateExpense(row, "12.345", d(2026, 12, 2), "Dining points", {},
                                                    "Late snack", "late night");
        CHECK(saved);
        REQUIRE(model.expenses().size() == 1);
        CHECK(model.expenses().at(0).note == "late night");
        CHECK(model.expenses().at(0).category == "Dining points");
        CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
        CHECK(controller.screen().totalSpending == spendingBefore);
        CHECK(controller.expenseForm(row)->paidWith == PaidWith::Card);
        if (!display.messages.empty())
            CHECK(display.messages.back().first != "Dining points use whole cents, like 12.50.");
        controller.setStore(nullptr);
    }
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 1);
    CHECK(reloaded.expenses().at(0).note == "late night");
    CHECK(reloaded.expenses().at(0).paidWith == ExpensePayment::Card);
}

TEST_CASE("the eight argument edit switches a Dining points expense to Dining Plus and back") {
    // 30.00 on Dec 3 with a 100.00 top-up on Dec 1: points 2,587.00 and Dining Plus 100.00.
    // Dining Plus takes the 30.00 (points 2,617.00, Dining Plus 70.00), then points take it back.
    Wired w;
    addQuarter(w.model);
    addTopUpEntry(w.model, d(2026, 12, 1), 10000);
    REQUIRE(addPoints(w, "30", "Benson"));
    const int row = rowOf(w.controller, "Benson");
    REQUIRE(row >= 0);
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::DiningPoints);

    REQUIRE(w.controller.updateExpense(row, "30", kToday, "Dining points", {}, "Benson", "", true));
    CHECK(w.model.expenses().at(0).paidWith == ExpensePayment::DiningPlus);
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::DiningPlus);
    CHECK(diningOf(w).pointsLeft == "2,617.00");
    CHECK(diningOf(w).diningPlus == "70.00");

    REQUIRE(w.controller.updateExpense(row, "30", kToday, "Dining points", {}, "Benson", "", false));
    CHECK(w.model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    CHECK(w.controller.expenseForm(row)->paidWith == PaidWith::DiningPoints);
    CHECK(diningOf(w).pointsLeft == "2,587.00");
    CHECK(diningOf(w).diningPlus == "100.00");
}
