// The AI spending plan in Quarter mode: BudgetController::spendingPlanInput describes the budget
// quarter holding today, and applySpendingPlan updates or creates budgets that span exactly that
// quarter. test_spending_plan.cpp covers the same two functions for a calendar month.
// Dates for 2026-27 (see test_quarter_period.cpp): Fall 2026 is Sep 21, 2026 to Jan 3, 2027;
// Winter 2027 is Jan 4 to Mar 29. Every case passes its own "today", so nothing depends on the
// real calendar. Expected numbers are worked out by hand.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "SpendingAdvisor.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

using namespace persistence_test;

namespace {
const QDate kToday(2026, 12, 3);  // a Thursday, inside Fall 2026
const QDate kFallStart(2026, 9, 21);
const QDate kFallEnd(2027, 1, 3);
const QDate kWinterStart(2027, 1, 4);
const QDate kWinterEnd(2027, 3, 29);
const QDate kDec1(2026, 12, 1);
const QDate kDec31(2026, 12, 31);

QString S(const char *text) { return QString::fromUtf8(text); }

struct QuarterWorld {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    QuarterWorld() { controller.setDisplay(&display); }

    // Monthly money and one Rent bill, which the quarter prorates by day.
    void bills(qint64 monthlyMoneyCents, qint64 rentCents) {
        IncomePlan plan;
        plan.monthlyMoneyCents = monthlyMoneyCents;
        FixedBill bill;
        bill.name = S("Rent");
        bill.amountCents = rentCents;
        plan.bills.append(bill);
        QString error;
        REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
    }
    void quarterMode(std::optional<qint64> quarterMoneyCents) {
        BudgetPeriodPlan plan;
        plan.kind = BudgetPeriodKind::Quarter;
        plan.quarterMoneyCents = quarterMoneyCents;
        QString error;
        REQUIRE_MESSAGE(model.setPeriodPlan(plan, &error), error.toStdString());
    }
    void budget(const char *category, qint64 cents, const QDate &start, const QDate &end) {
        QString error;
        REQUIRE_MESSAGE(model.addBudget({S(category), cents, start, end}, &error), error.toStdString());
    }
    void spend(const char *amount, const char *category, const QDate &date) {
        QString error;
        REQUIRE_MESSAGE(model.addExpense(S(amount), date, S(category), &error), error.toStdString());
    }
    const AdvisorCategory *category(const AdvisorInput &input, const char *name) const {
        for (const AdvisorCategory &c : input.categories)
            if (c.name == S(name)) return &c;
        return nullptr;
    }
    // The budget for a category that runs exactly start..end, or nullptr.
    const Budget *budgetFor(const char *category, const QDate &start, const QDate &end) const {
        for (const Budget &b : model.budgets())
            if (b.category == S(category) && b.startDate == start && b.endDate == end) return &b;
        return nullptr;
    }
};

SpendingPlan planOf(std::initializer_list<std::pair<const char *, qint64>> items) {
    SpendingPlan plan;
    plan.summary = S("A plan.");
    plan.weekLeftCents = 5000;
    for (const auto &item : items) {
        PlanRecommendation r;
        r.category = S(item.first);
        r.amountCents = item.second;
        r.reason = S("Because.");
        plan.recommendations.append(r);
    }
    return plan;
}
}  // namespace

// ---- spendingPlanInput -----------------------------------------------------------------------

TEST_CASE("quarter spending plan input names the quarter holding today") {
    QuarterWorld w;
    w.quarterMode(500000);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    CHECK(input.period == BudgetPeriodKind::Quarter);
    CHECK(input.periodLabel == S("Fall 2026 \xC2\xB7 Sep 21 to Jan 3"));
}

TEST_CASE("quarter spending plan input counts the days left to the quarter's end, today included") {
    QuarterWorld w;
    w.quarterMode(500000);

    // Dec 3 to Dec 31 is 29 days, plus Jan 1 to Jan 3.
    CHECK(w.controller.spendingPlanInput(kToday).daysLeft == 32);
    CHECK(w.controller.spendingPlanInput(QDate(2027, 1, 3)).daysLeft == 1);
    CHECK(w.controller.spendingPlanInput(kFallStart).daysLeft == 105);
}

TEST_CASE("quarter spending plan input moves to the next quarter when today does") {
    QuarterWorld w;
    w.quarterMode(500000);

    // Jan 4 to Mar 29: 28 days in January, 28 in February, 29 in March.
    const AdvisorInput input = w.controller.spendingPlanInput(kWinterStart);
    CHECK(input.period == BudgetPeriodKind::Quarter);
    CHECK(input.periodLabel == S("Winter 2027 \xC2\xB7 Jan 4 to Mar 29"));
    CHECK(input.daysLeft == 85);
}

TEST_CASE("quarter spending plan input uses the quarter money, not the monthly money") {
    QuarterWorld w;
    w.bills(200000, 0);
    w.quarterMode(500000);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    CHECK(input.moneyCents == 500000);
}

TEST_CASE("quarter spending plan input takes the bills prorated over the quarter out of what is available") {
    QuarterWorld w;
    w.bills(200000, 93000);  // $930.00 a month; 319000 over the 105 days of Fall
    w.quarterMode(500000);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    CHECK(input.billsCents == 319000);
    CHECK(SpendingAdvisor::availableCents(input) == 181000);
}

TEST_CASE("quarter spending plan input leaves the money unset when no quarter money was given") {
    QuarterWorld w;
    w.bills(200000, 0);
    w.quarterMode(std::nullopt);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    CHECK(input.period == BudgetPeriodKind::Quarter);
    CHECK(input.moneyCents == -1);
    CHECK(SpendingAdvisor::availableCents(input) == -1);
}

TEST_CASE("quarter spending plan input reads each category's budget and spending over exactly the quarter") {
    QuarterWorld w;
    w.quarterMode(500000);
    w.budget("Groceries", 40000, kFallStart, kFallEnd);  // the quarter's own budget
    w.budget("Dining out", 9000, kDec1, kDec31);         // a December budget is not the quarter's
    w.spend("10.00", "Groceries", kFallStart);           // first day of the quarter
    w.spend("20.50", "Groceries", kDec1);
    w.spend("99.00", "Groceries", QDate(2026, 9, 20));   // the day before the quarter
    w.spend("7.00", "Groceries", QDate(2027, 1, 4));     // the day after it

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    const AdvisorCategory *groceries = w.category(input, "Groceries");
    REQUIRE(groceries != nullptr);
    CHECK(groceries->budgetCents == 40000);
    CHECK(groceries->spentCents == 3050);
    const AdvisorCategory *dining = w.category(input, "Dining out");
    REQUIRE(dining != nullptr);
    CHECK(dining->budgetCents == -1);
}

TEST_CASE("quarter spending plan input averages the three calendar months before today's month") {
    QuarterWorld w;
    w.quarterMode(500000);
    w.spend("30.00", "Groceries", QDate(2026, 9, 25));   // September
    w.spend("60.00", "Groceries", QDate(2026, 10, 10));  // October
    w.spend("90.00", "Groceries", QDate(2026, 11, 30));  // November
    w.spend("500.00", "Groceries", QDate(2026, 8, 31));  // before the three months
    w.spend("500.00", "Groceries", kDec1);               // today's month

    const AdvisorCategory *groceries = w.category(w.controller.spendingPlanInput(kToday), "Groceries");

    REQUIRE(groceries != nullptr);
    CHECK(groceries->averageCents == 6000);  // (3000 + 6000 + 9000) / 3
}

TEST_CASE("quarter spending plan input sums the subscriptions as a monthly total") {
    QuarterWorld w;
    w.quarterMode(500000);
    Subscription netflix;
    netflix.name = S("Netflix");
    netflix.amountCents = 1549;
    netflix.billingDay = 5;
    netflix.lastChargedMonth = QDate(2026, 12, 1);
    QString error;
    REQUIRE_MESSAGE(w.model.addSubscription(netflix, &error), error.toStdString());

    CHECK(w.controller.spendingPlanInput(kToday).subscriptionsCents == 1549);
}

// ---- applySpendingPlan -----------------------------------------------------------------------

TEST_CASE("quarter apply spending plan creates a budget spanning exactly the quarter") {
    QuarterWorld w;
    w.quarterMode(500000);

    CHECK(w.controller.applySpendingPlan(planOf({{"Groceries", 18025}, {"Dining out", 5000}}), kToday) == 2);

    const Budget *groceries = w.budgetFor("Groceries", kFallStart, kFallEnd);
    REQUIRE(groceries != nullptr);
    CHECK(groceries->amountCents == 18025);
    const Budget *dining = w.budgetFor("Dining out", kFallStart, kFallEnd);
    REQUIRE(dining != nullptr);
    CHECK(dining->amountCents == 5000);
    CHECK(w.model.budgets().size() == 2);
}

TEST_CASE("quarter apply spending plan updates the quarter's budget instead of adding a second one") {
    QuarterWorld w;
    w.quarterMode(500000);
    w.budget("Groceries", 10000, kFallStart, kFallEnd);

    CHECK(w.controller.applySpendingPlan(planOf({{"Groceries", 18025}, {"Dining out", 5000}}), kToday) == 2);

    const Budget *groceries = w.budgetFor("Groceries", kFallStart, kFallEnd);
    REQUIRE(groceries != nullptr);
    CHECK(groceries->amountCents == 18025);
    int groceriesBudgets = 0;
    for (const Budget &b : w.model.budgets())
        if (b.category == S("Groceries")) ++groceriesBudgets;
    CHECK(groceriesBudgets == 1);
    CHECK(w.model.budgets().size() == 2);
}

TEST_CASE("quarter apply spending plan leaves a budget for other dates alone and adds the quarter's own") {
    QuarterWorld w;
    w.quarterMode(500000);
    const QDate augStart(2026, 8, 1), augEnd(2026, 8, 31);  // before the quarter, so no overlap
    w.budget("Groceries", 10000, augStart, augEnd);

    CHECK(w.controller.applySpendingPlan(planOf({{"Groceries", 18025}}), kToday) == 1);

    const Budget *august = w.budgetFor("Groceries", augStart, augEnd);
    REQUIRE(august != nullptr);
    CHECK(august->amountCents == 10000);
    const Budget *quarter = w.budgetFor("Groceries", kFallStart, kFallEnd);
    REQUIRE(quarter != nullptr);
    CHECK(quarter->amountCents == 18025);
}

TEST_CASE("quarter apply spending plan asks about a same-category budget that overlaps the quarter") {
    // A December-only Groceries budget is not the quarter's own, so the plan tries to create the
    // quarter's. The two overlap, so the controller asks the duplicate-budget question and stops.
    QuarterWorld w;
    w.quarterMode(500000);
    w.budget("Groceries", 10000, kDec1, kDec31);

    CHECK(w.controller.applySpendingPlan(planOf({{"Groceries", 18025}}), kToday) == 0);

    CHECK(w.display.conflicts.size() == 1);
    const Budget *december = w.budgetFor("Groceries", kDec1, kDec31);
    REQUIRE(december != nullptr);
    CHECK(december->amountCents == 10000);
    CHECK(w.budgetFor("Groceries", kFallStart, kFallEnd) == nullptr);
}

TEST_CASE("quarter apply spending plan uses the quarter holding the day it is applied") {
    QuarterWorld w;
    w.quarterMode(500000);

    CHECK(w.controller.applySpendingPlan(planOf({{"Groceries", 9000}}), QDate(2027, 2, 10)) == 1);

    CHECK(w.budgetFor("Groceries", kWinterStart, kWinterEnd) != nullptr);
    CHECK(w.budgetFor("Groceries", kFallStart, kFallEnd) == nullptr);
}

TEST_CASE("quarter apply spending plan feeds the next plan input as the quarter's budget") {
    QuarterWorld w;
    w.quarterMode(500000);
    REQUIRE(w.controller.applySpendingPlan(planOf({{"Groceries", 18025}}), kToday) == 1);

    const AdvisorCategory *groceries = w.category(w.controller.spendingPlanInput(kToday), "Groceries");

    REQUIRE(groceries != nullptr);
    CHECK(groceries->budgetCents == 18025);
}

// A purchase logged in the "Dining points" category is an expense paid with points, so the points
// the AI plan is told about must already have it taken off.
TEST_CASE("spending plan dining points left counts purchases logged as Dining points expenses") {
    QuarterWorld w;
    w.quarterMode(500000);
    DiningQuarter quarter;  // a Custom quarter holding kToday, starting with 2,617.00 points
    quarter.name = "Fall 2026";
    quarter.plan = "Custom";
    quarter.start = kDec1;
    quarter.end = QDate(2027, 2, 28);
    quarter.startingCents = 261700;
    QString error;
    REQUIRE_MESSAGE(w.model.addDiningQuarter(quarter, &error), error.toStdString());

    // 100.00 in points on Dec 2, so 2,617.00 - 100.00 = 2,517.00 points are left.
    REQUIRE(w.controller.addExpense(S("100"), QDate(2026, 12, 2), "Dining points", {}, S("scu dining")));

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);

    CHECK(input.hasDining);
    CHECK(input.diningPointsLeft == doctest::Approx(2517.00));
}
