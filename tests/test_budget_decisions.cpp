// Budget decisions: a change that would quietly cost the student something is explained
// before it is saved. The controller asks the display one question (askDecision), keeps the
// change pending, and resolveDecision carries out the answer. A fake display records every
// question. Savings means income - fixed bills - monthly budget and only exists with an
// income; a student on an allowance has no income and sees the monthly budget change instead.
//
// Standard seed: income $1,500.00, Rent $500.00, monthly budget $700.00, so savings $300.00.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QElapsedTimer>
#include <QString>

#include <optional>

using namespace persistence_test;

namespace {
const QDate kNov1(2026, 11, 1);
const QDate kNov20(2026, 11, 20);
const QDate kNov30(2026, 11, 30);
const QDate kDec1(2026, 12, 1);
const QDate kDec5(2026, 12, 5);
const QDate kDec10(2026, 12, 10);
const QDate kDec20(2026, 12, 20);
const QDate kDec31(2026, 12, 31);

QString S(const char *text) { return QString::fromUtf8(text); }

// A controller on a fake display. Nothing is seeded; each test says what it needs.
struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Wired() { controller.setDisplay(&display); }

    // Forget everything shown so far, so a test sees only what its action does.
    void quiet() { display = FakeDisplay(); }

    void income(qint64 incomeCents, qint64 rentCents, std::optional<qint64> monthlyCents) {
        IncomePlan plan;
        plan.monthlyIncomeCents = incomeCents;
        if (rentCents > 0) plan.bills.append({S("Rent"), rentCents});
        REQUIRE(model.setIncomePlan(plan));
        if (monthlyCents) REQUIRE(model.setMonthlyBudgetCents(monthlyCents));
        quiet();
    }
    void standard() { income(150000, 50000, 70000); }

    // No income: the student lives on an allowance.
    void allowance(std::optional<qint64> monthlyCents) {
        REQUIRE(model.setIncomePlan(IncomePlan{}));
        if (monthlyCents) REQUIRE(model.setMonthlyBudgetCents(monthlyCents));
        quiet();
    }

    void budget(const char *category, qint64 cents, const QDate &start, const QDate &end) {
        REQUIRE(model.addBudget({S(category), cents, start, end}));
        quiet();
    }
    void spend(const char *amount, const QDate &date, const char *category) {
        REQUIRE(model.addExpense(S(amount), date, S(category)));
        quiet();
    }
    // Groceries $100.00 for December with $92.00 spent: $8.00 left.
    void groceriesNearTheEdge() {
        budget("Groceries", 10000, kDec1, kDec31);
        spend("92.00", kDec5, "Groceries");
    }

    const DecisionPrompt &asked() const {
        REQUIRE(display.decisions.size() == 1);
        return display.decisions.front();
    }
    qint64 monthly() const { return model.monthlyBudgetCents().value_or(-1); }
    qint64 bills() const { return model.incomePlan() ? model.incomePlan()->billsCents() : -1; }
    qint64 incomeCents() const {
        return model.incomePlan() && model.incomePlan()->monthlyIncomeCents
                   ? *model.incomePlan()->monthlyIncomeCents
                   : -1;
    }
    qint64 groceries() const {
        for (const Budget &b : model.budgets())
            if (b.category == S("Groceries")) return b.amountCents;
        return -1;
    }
    bool hasBudget(const char *category) const {
        for (const Budget &b : model.budgets())
            if (b.category == S(category)) return true;
        return false;
    }
    qsizetype budgetCount() const { return model.budgets().size(); }
    qsizetype expenseCount() const { return model.expenses().size(); }
};

MonthPlanEntry incomeEntry(const QString &income, const QVector<BillEntry> &bills,
                           const QString &budget) {
    MonthPlanEntry entry;
    entry.source = MoneySource::Income;
    entry.incomeText = income;
    entry.bills = bills;
    entry.monthlyBudgetText = budget;
    return entry;
}

MonthPlanEntry allowanceEntry(const QString &budget) {
    MonthPlanEntry entry;
    entry.source = MoneySource::Allowance;
    entry.monthlyBudgetText = budget;
    return entry;
}

const QVector<BillEntry> kRent500 = {{S("Rent"), S("500")}};
}  // namespace

// ---- Scenario 1: the categories add up past the monthly budget ----

TEST_CASE("scenario 1: a new category budget past the monthly budget asks before saving") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    CHECK_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly budget"));
    CHECK(p.beforeLabel == S("Monthly savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$250.00"));
    CHECK_FALSE(p.afterIsNegative);
    CHECK(p.leftLabel == S("Keep my savings"));
    CHECK(p.rightLabel == S("Save less"));
    CHECK(p.reason.contains(S("$50")));
    CHECK_FALSE(p.leftOpensBudget);
    // Nothing was saved while the question is open.
    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
    CHECK(w.display.screens.empty());
}

TEST_CASE("scenario 1: Save less raises the monthly budget by the over amount and saves the budget") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.budgetCount() == 2);
    CHECK(w.groceries() == 70000);
    CHECK(w.monthly() == 75000);
    CHECK(w.display.decisions.size() == 1);
}

TEST_CASE("scenario 1: Keep my savings saves nothing and hands back the largest amount that fits") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));

    CHECK(w.asked().fitAmount == S("650.00"));
    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("scenario 1: an allowance student sees the monthly budget change, not savings") {
    Wired w;
    w.allowance(70000);
    w.budget("Misc", 5000, kDec1, kDec31);

    CHECK_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly budget"));
    CHECK(p.beforeLabel == S("Monthly budget"));
    CHECK(p.before == S("$700.00"));
    CHECK(p.after == S("$750.00"));
    CHECK(p.leftLabel == S("Keep $700"));
    CHECK(p.rightLabel == S("Raise budget"));
    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("scenario 1: an allowance student's Raise budget saves, and Keep $700 gives the fit back") {
    SUBCASE("Raise budget raises the monthly budget and saves the budget") {
        Wired w;
        w.allowance(70000);
        w.budget("Misc", 5000, kDec1, kDec31);
        REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.monthly() == 75000);
        CHECK(w.groceries() == 70000);
    }
    SUBCASE("Keep $700 saves nothing and returns the largest amount that fits") {
        Wired w;
        w.allowance(70000);
        w.budget("Misc", 5000, kDec1, kDec31);
        REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.asked().fitAmount == S("650.00"));
        CHECK(w.monthly() == 70000);
        CHECK(w.budgetCount() == 1);
    }
}

TEST_CASE("scenario 1: changing a category budget upward past the monthly budget asks too") {
    Wired w;
    w.standard();
    w.budget("Food", 40000, kDec1, kDec31);
    w.budget("Groceries", 25000, kDec1, kDec31);  // 650 of 700, fits

    CHECK_FALSE(w.controller.updateBudget(1, S("Groceries"), S("350.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly budget"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$250.00"));
    CHECK(w.groceries() == 25000);  // not saved yet

    SUBCASE("Save less raises the monthly budget and saves the new amount") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.groceries() == 35000);
        CHECK(w.monthly() == 75000);
    }
    SUBCASE("Keep my savings saves nothing and returns the largest amount that fits") {
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.asked().fitAmount == S("300.00"));
        CHECK(w.groceries() == 25000);
        CHECK(w.monthly() == 70000);
    }
}

TEST_CASE("scenario 1: nothing is asked without a monthly budget or when the categories fit") {
    SUBCASE("no monthly budget set") {
        Wired w;
        w.income(150000, 50000, std::nullopt);
        CHECK(w.controller.createBudget(S("Groceries"), S("900.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 90000);
    }
    SUBCASE("the categories add up to exactly the monthly budget") {
        Wired w;
        w.standard();
        w.budget("Food", 40000, kDec1, kDec31);
        CHECK(w.controller.createBudget(S("Groceries"), S("300.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 30000);
    }
}

TEST_CASE("scenario 1: a budget that spans two months is judged by the worst month") {
    // Trip runs Nov 20 to Dec 10, so it counts in full in November and in December. Whichever
    // month is the worst, the gap is $100.00.
    // Plain loops instead of sub-cases: each pass builds its own setup and checks its answer.
    for (const bool novWorse : {false, true}) {
        for (const DecisionChoice choice : {DecisionChoice::Right, DecisionChoice::Left}) {
            Wired w;
            w.standard();
            w.budget("Food", novWorse ? 45000 : 40000, kNov1, kNov30);
            w.budget("Dorm", novWorse ? 40000 : 45000, kDec1, kDec31);

            CHECK_FALSE(w.controller.createBudget(S("Trip"), S("350.00"), kNov20, kDec10));

            const DecisionPrompt &p = w.asked();
            CHECK(p.title == S("This goes over your monthly budget"));
            CHECK(p.before == S("$300.00"));
            CHECK(p.after == S("$200.00"));
            CHECK(p.reason.contains(S("$100")));

            if (choice == DecisionChoice::Right) {
                CHECK(w.controller.resolveDecision(DecisionChoice::Right));
                CHECK(w.monthly() == 80000);
                CHECK(w.hasBudget("Trip"));
            } else {
                CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
                CHECK(w.asked().fitAmount == S("250.00"));
                CHECK(w.monthly() == 70000);
                CHECK_FALSE(w.hasBudget("Trip"));
            }
        }
    }
}

// ---- Scenario 2: raising the monthly budget itself ----

TEST_CASE("scenario 2: raising the monthly budget of an income student asks before saving") {
    Wired w;
    w.standard();

    CHECK_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("750"))));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Raising your budget lowers savings"));
    CHECK(p.beforeLabel == S("Monthly savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$250.00"));
    CHECK_FALSE(p.afterIsNegative);
    CHECK(p.leftLabel == S("Keep my savings"));
    CHECK(p.rightLabel == S("Save less"));
    CHECK(w.monthly() == 70000);
    CHECK(w.display.screens.empty());
}

TEST_CASE("scenario 2: Save less saves the raise and Keep my savings puts back the old amount") {
    SUBCASE("Save less") {
        Wired w;
        w.standard();
        REQUIRE_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("750"))));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.monthly() == 75000);
    }
    SUBCASE("Keep my savings") {
        Wired w;
        w.standard();
        REQUIRE_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("750"))));
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.asked().fitAmount == S("700.00"));
        CHECK(w.monthly() == 70000);
    }
}

TEST_CASE("scenario 2: no question for an allowance raise, a first-time set, a cut or no change") {
    SUBCASE("an allowance student raises the monthly budget") {
        Wired w;
        w.allowance(70000);
        CHECK(w.controller.saveMonthPlan(allowanceEntry(S("750"))));
        CHECK(w.monthly() == 75000);
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("an income student sets the monthly budget for the first time") {
        Wired w;
        w.income(150000, 50000, std::nullopt);
        CHECK(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("700"))));
        CHECK(w.monthly() == 70000);
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("lowering the monthly budget") {
        Wired w;
        w.standard();
        CHECK(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("650"))));
        CHECK(w.monthly() == 65000);
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("saving the same plan again") {
        Wired w;
        w.standard();
        CHECK(w.controller.saveMonthPlan(incomeEntry(S("1500"), kRent500, S("700"))));
        CHECK(w.display.decisions.empty());
    }
}

// ---- Scenario 3: the change would spend more than the student earns ----

TEST_CASE("scenario 3: raising the budget past income minus bills asks the spend-more-than-you-earn question") {
    Wired w;
    w.income(100000, 30000, 60000);  // savings $100.00

    CHECK_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1000"), {{S("Rent"), S("300")}}, S("800"))));

    // One question, and it replaces scenario 2's.
    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("You'd spend more than you earn"));
    CHECK(p.beforeLabel == S("Each month"));
    CHECK(p.after == S("$100.00 short"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftLabel == S("Go back"));
    CHECK(p.rightLabel == S("I'll cover it"));
    CHECK(w.monthly() == 60000);
}

TEST_CASE("scenario 3: Go back saves nothing and I'll cover it saves") {
    SUBCASE("Go back") {
        Wired w;
        w.income(100000, 30000, 60000);
        REQUIRE_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1000"), {{S("Rent"), S("300")}}, S("800"))));
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.monthly() == 60000);
    }
    SUBCASE("I'll cover it") {
        Wired w;
        w.income(100000, 30000, 60000);
        REQUIRE_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1000"), {{S("Rent"), S("300")}}, S("800"))));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.monthly() == 80000);
    }
}

TEST_CASE("scenario 3: a category budget that pushes savings below zero replaces scenario 1's sheet") {
    Wired w;
    w.income(100000, 30000, 60000);  // savings $100.00
    w.budget("Food", 30000, kDec1, kDec31);

    // 300 + 450 = 750: $150 over, so the monthly budget would rise to 750 and savings to -$50.
    CHECK_FALSE(w.controller.createBudget(S("Groceries"), S("450.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();  // exactly one sheet
    CHECK(p.title == S("You'd spend more than you earn"));
    CHECK(p.after == S("$50.00 short"));
    CHECK(p.afterIsNegative);
    CHECK(w.budgetCount() == 1);

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.hasBudget("Groceries"));
    CHECK(w.monthly() == 75000);
}

TEST_CASE("scenario 3: a bill that pushes savings below zero replaces scenario 4's sheet") {
    Wired w;
    w.income(100000, 30000, 60000);  // savings $100.00

    CHECK_FALSE(w.controller.saveIncomePlan(S("1000"), {{S("Rent"), S("500")}}));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("You'd spend more than you earn"));
    CHECK(p.after == S("$100.00 short"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftLabel == S("Go back"));
    CHECK(w.bills() == 30000);

    SUBCASE("I'll cover it saves the bill and leaves the monthly budget") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.bills() == 50000);
        CHECK(w.monthly() == 60000);
    }
    SUBCASE("Go back saves nothing") {
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.bills() == 30000);
    }
}

// ---- Scenario 4: a new or higher fixed bill ----

TEST_CASE("scenario 4: adding a bill asks, and shows the savings before and after") {
    Wired w;
    w.standard();

    CHECK_FALSE(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("500")}, {S("Phone"), S("50")}}));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This bill lowers your savings"));
    CHECK(p.beforeLabel == S("Monthly savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$250.00"));
    CHECK_FALSE(p.afterIsNegative);
    CHECK(p.leftLabel == S("Lower my budget"));
    CHECK(p.rightLabel == S("Save less"));
    CHECK(w.bills() == 50000);  // nothing saved yet
}

TEST_CASE("scenario 4: Lower my budget saves the bills and lowers the monthly budget by the increase") {
    Wired w;
    w.standard();
    REQUIRE_FALSE(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("500")}, {S("Phone"), S("50")}}));

    CHECK(w.controller.resolveDecision(DecisionChoice::Left));

    CHECK(w.bills() == 55000);
    CHECK(w.monthly() == 65000);
}

TEST_CASE("scenario 4: Save less saves the bills only") {
    Wired w;
    w.standard();
    REQUIRE_FALSE(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("500")}, {S("Phone"), S("50")}}));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.bills() == 55000);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("scenario 4: a higher bill in the month sheet asks, and Lower my budget cuts by the increase") {
    Wired w;
    w.standard();

    CHECK_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1500"), {{S("Rent"), S("600")}}, S("700"))));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This bill lowers your savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$200.00"));
    CHECK(w.bills() == 50000);

    CHECK(w.controller.resolveDecision(DecisionChoice::Left));
    CHECK(w.bills() == 60000);
    CHECK(w.monthly() == 60000);
}

TEST_CASE("scenario 4: no question for a lower bill, without a monthly budget, or for an allowance") {
    SUBCASE("the bill goes down") {
        Wired w;
        w.standard();
        CHECK(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("400")}}));
        CHECK(w.display.decisions.empty());
        CHECK(w.bills() == 40000);
    }
    SUBCASE("no monthly budget is set") {
        Wired w;
        w.income(150000, 50000, std::nullopt);
        CHECK(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("600")}}));
        CHECK(w.display.decisions.empty());
        CHECK(w.bills() == 60000);
    }
    SUBCASE("the student has no income") {
        Wired w;
        w.allowance(70000);
        CHECK(w.controller.saveIncomePlan(QString(), {{S("Rent"), S("500")}}));
        CHECK(w.display.decisions.empty());
        CHECK(w.bills() == 50000);
    }
}

// ---- Scenario 5: income lowered below bills plus the monthly budget ----

TEST_CASE("scenario 5: lowering income below bills plus the monthly budget asks") {
    Wired w;
    w.standard();

    CHECK_FALSE(w.controller.saveIncomePlan(S("1100"), {{S("Rent"), S("500")}}));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Your budget no longer fits"));
    CHECK(p.beforeLabel == S("Monthly savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftLabel == S("Fix my budget"));
    CHECK(p.leftOpensBudget);
    CHECK(p.rightLabel == S("Keep for now"));
    CHECK(w.incomeCents() == 150000);  // nothing saved yet
}

TEST_CASE("scenario 5: both choices save the lower income, and only Fix my budget opens the Budgets tab") {
    SUBCASE("Fix my budget") {
        Wired w;
        w.standard();
        REQUIRE_FALSE(w.controller.saveIncomePlan(S("1100"), {{S("Rent"), S("500")}}));
        CHECK(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.incomeCents() == 110000);
    }
    SUBCASE("Keep for now") {
        Wired w;
        w.standard();
        REQUIRE_FALSE(w.controller.saveIncomePlan(S("1100"), {{S("Rent"), S("500")}}));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.incomeCents() == 110000);
    }
}

TEST_CASE("scenario 5: from the month sheet it keeps its own sheet instead of scenario 3's") {
    Wired w;
    w.standard();

    CHECK_FALSE(w.controller.saveMonthPlan(incomeEntry(S("1100"), kRent500, S("700"))));

    const DecisionPrompt &p = w.asked();  // exactly one sheet
    CHECK(p.title == S("Your budget no longer fits"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftOpensBudget);
}

TEST_CASE("scenario 5: lowering income is fine while it still covers bills plus the monthly budget") {
    SUBCASE("it still fits") {
        Wired w;
        w.standard();
        CHECK(w.controller.saveIncomePlan(S("1300"), {{S("Rent"), S("500")}}));
        CHECK(w.display.decisions.empty());
        CHECK(w.incomeCents() == 130000);
    }
    SUBCASE("there is no monthly budget to outgrow") {
        Wired w;
        w.income(150000, 50000, std::nullopt);
        CHECK(w.controller.saveIncomePlan(S("400"), {{S("Rent"), S("500")}}));
        CHECK(w.display.decisions.empty());
    }
}

// ---- Scenario 6: an expense takes a category over its budget ----

TEST_CASE("scenario 6: an expense that takes a category over asks and saves nothing") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();

    CHECK_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Groceries is $12.40 over"));
    CHECK(p.beforeLabel == S("Groceries left"));
    CHECK(p.before == S("$8.00"));
    CHECK(p.after == S("-$12.40"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftLabel == S("Leave it over"));
    CHECK(p.rightLabel == S("Cover from savings"));
    CHECK(p.reason.contains(S("$12.40")));
    CHECK(w.expenseCount() == 1);
    CHECK(w.groceries() == 10000);
    CHECK(w.display.screens.empty());
}

TEST_CASE("scenario 6: Leave it over saves the expense and leaves every budget alone") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Left));

    CHECK(w.expenseCount() == 2);
    CHECK(w.groceries() == 10000);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("scenario 6: Cover from savings saves the expense and raises Groceries and the monthly budget") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.expenseCount() == 2);
    CHECK(w.groceries() == 11240);
    CHECK(w.monthly() == 71240);
}

TEST_CASE("scenario 6: without a monthly budget only the category is raised") {
    Wired w;
    w.income(150000, 50000, std::nullopt);
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.groceries() == 11240);
    CHECK_FALSE(w.model.monthlyBudgetCents().has_value());
}

TEST_CASE("scenario 6: an allowance student is offered Raise Groceries") {
    Wired w;
    w.allowance(70000);
    w.groceriesNearTheEdge();

    CHECK_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.asked().title == S("Groceries is $12.40 over"));
    CHECK(w.asked().rightLabel == S("Raise Groceries"));
    CHECK(w.asked().leftLabel == S("Leave it over"));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.expenseCount() == 2);
    CHECK(w.groceries() == 11240);
    CHECK(w.monthly() == 71240);
}

TEST_CASE("scenario 6: a fractional-cent expense shows the exact over amount and the raise rounds up") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();

    CHECK_FALSE(w.controller.addExpense(S("20.405"), kDec10, S("Groceries")));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Groceries is $12.405 over"));
    CHECK(p.before == S("$8.00"));
    CHECK(p.after == S("-$12.405"));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.groceries() == 11241);
    CHECK(w.monthly() == 71241);
}

TEST_CASE("scenario 6: editing an expense so it takes a category over asks too") {
    Wired w;
    w.standard();
    w.budget("Groceries", 10000, kDec1, kDec31);
    w.spend("80.00", kDec5, "Groceries");
    w.spend("12.00", kDec20, "Groceries");  // newest, so shown row 0; 92.00 spent

    SUBCASE("4 arguments") {
        CHECK_FALSE(w.controller.updateExpense(0, S("32.40"), kDec20, S("Groceries")));
    }
    SUBCASE("5 arguments") {
        CHECK_FALSE(w.controller.updateExpense(0, S("32.40"), kDec20, S("Groceries"), {}));
    }
    SUBCASE("6 arguments") {
        CHECK_FALSE(w.controller.updateExpense(0, S("32.40"), kDec20, S("Groceries"), {}, S("Milk")));
    }
    SUBCASE("7 arguments") {
        CHECK_FALSE(w.controller.updateExpense(0, S("32.40"), kDec20, S("Groceries"), {}, S("Milk"), S("")));
    }

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Groceries is $12.40 over"));
    CHECK(p.before == S("$8.00"));
    CHECK(p.after == S("-$12.40"));
    CHECK(w.model.totalSpendingCents() == 9200);  // not saved yet

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.model.totalSpendingCents() == 11240);
    CHECK(w.groceries() == 11240);
    CHECK(w.monthly() == 71240);
}

TEST_CASE("scenario 6: moving an expense into a category can take it over") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    REQUIRE(w.model.addExpense(S("20.40"), kDec10, QString()));  // uncategorized, newest: row 0
    w.quiet();

    CHECK_FALSE(w.controller.updateExpense(0, S("20.40"), kDec10, S("Groceries")));

    CHECK(w.asked().title == S("Groceries is $12.40 over"));
    CHECK(w.asked().before == S("$8.00"));
    CHECK(w.asked().after == S("-$12.40"));
}

TEST_CASE("scenario 6: a second expense in a category that is already over does not ask") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    w.spend("20.40", kDec10, "Groceries");  // already $12.40 over

    CHECK(w.controller.addExpense(S("5.00"), kDec20, S("Groceries")));

    CHECK(w.display.decisions.empty());
    CHECK(w.expenseCount() == 3);
    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().first.contains(S("Groceries is $17.40 over budget.")));
    CHECK(w.display.messages.back().second);  // still shown as a warning
}

TEST_CASE("scenario 6: an expense that stays within its budget, or has no budget, does not ask") {
    SUBCASE("it lands exactly on the budget") {
        Wired w;
        w.standard();
        w.groceriesNearTheEdge();
        CHECK(w.controller.addExpense(S("8.00"), kDec10, S("Groceries")));
        CHECK(w.display.decisions.empty());
        CHECK(w.expenseCount() == 2);
    }
    SUBCASE("it has no category") {
        Wired w;
        w.standard();
        w.groceriesNearTheEdge();
        CHECK(w.controller.addExpense(S("500.00"), kDec10));
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("its category has no budget") {
        Wired w;
        w.standard();
        w.groceriesNearTheEdge();
        CHECK(w.controller.addExpense(S("500.00"), kDec10, S("Transport")));
        CHECK(w.display.decisions.empty());
    }
}

// ---- Scenario 7: a category budget lowered below what is already spent ----

TEST_CASE("scenario 7: lowering a budget below what is spent asks before saving") {
    Wired w;
    w.standard();
    w.budget("Groceries", 12000, kDec1, kDec31);
    w.spend("80.00", kDec5, "Groceries");

    CHECK_FALSE(w.controller.updateBudget(0, S("Groceries"), S("60.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Groceries has already spent $80.00"));
    CHECK(p.beforeLabel == S("Groceries left"));
    CHECK(p.before == S("$40.00"));
    CHECK(p.after == S("-$20.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.leftLabel == S("Go back"));
    CHECK(p.rightLabel == S("Set $60 anyway"));
    CHECK(w.groceries() == 12000);
}

TEST_CASE("scenario 7: Set $60 anyway saves and Go back changes nothing") {
    SUBCASE("Set $60 anyway") {
        Wired w;
        w.standard();
        w.budget("Groceries", 12000, kDec1, kDec31);
        w.spend("80.00", kDec5, "Groceries");
        REQUIRE_FALSE(w.controller.updateBudget(0, S("Groceries"), S("60.00"), kDec1, kDec31));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.groceries() == 6000);
    }
    SUBCASE("Go back") {
        Wired w;
        w.standard();
        w.budget("Groceries", 12000, kDec1, kDec31);
        w.spend("80.00", kDec5, "Groceries");
        REQUIRE_FALSE(w.controller.updateBudget(0, S("Groceries"), S("60.00"), kDec1, kDec31));
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.groceries() == 12000);
    }
}

TEST_CASE("scenario 7: changing only the amount of a budget asks the same question") {
    Wired w;
    w.standard();
    w.budget("Groceries", 12000, kDec1, kDec31);
    w.spend("80.00", kDec5, "Groceries");

    CHECK_FALSE(w.controller.updateBudgetAmount(0, S("60.00")));

    CHECK(w.asked().title == S("Groceries has already spent $80.00"));
    CHECK(w.groceries() == 12000);
}

TEST_CASE("scenario 7: no question when the new amount still covers what was spent or is higher") {
    SUBCASE("lowered but still above the spending") {
        Wired w;
        w.standard();
        w.budget("Groceries", 12000, kDec1, kDec31);
        w.spend("80.00", kDec5, "Groceries");
        CHECK(w.controller.updateBudget(0, S("Groceries"), S("90.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 9000);
    }
    SUBCASE("raised") {
        Wired w;
        w.standard();
        w.budget("Groceries", 12000, kDec1, kDec31);
        w.spend("80.00", kDec5, "Groceries");
        CHECK(w.controller.updateBudget(0, S("Groceries"), S("150.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("nothing spent yet") {
        Wired w;
        w.standard();
        w.budget("Groceries", 12000, kDec1, kDec31);
        CHECK(w.controller.updateBudget(0, S("Groceries"), S("20.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
    }
}

// ---- An allowance student never meets scenarios 2, 3, 4 or 5 ----

TEST_CASE("an allowance student is not asked about savings, bills or income") {
    SUBCASE("raising the monthly budget") {
        Wired w;
        w.allowance(70000);
        CHECK(w.controller.saveMonthPlan(allowanceEntry(S("2000"))));
        CHECK(w.monthly() == 200000);
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("adding a fixed bill") {
        Wired w;
        w.allowance(70000);
        CHECK(w.controller.saveIncomePlan(QString(), {{S("Phone"), S("5000")}}));
        CHECK(w.bills() == 500000);
        CHECK(w.display.decisions.empty());
    }
}

// ---- Answering: dismiss, nothing pending, stale data, one question at a time ----

TEST_CASE("dismissing the sheet changes nothing and answers false") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));

    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
    // The question is closed: a late answer does nothing either.
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("an answer with nothing pending does nothing and answers false") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));

    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("an answer after the data changed meanwhile says nothing was changed") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    // Something else changes the data straight on the model while the sheet is open.
    REQUIRE(w.model.addExpense(S("1.00"), kDec5, S("Misc")));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));

    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().first == S("Nothing was changed."));
    CHECK(w.budgetCount() == 1);
    CHECK(w.monthly() == 70000);
}

TEST_CASE("a pending delete question is replaced by a decision, so answering the delete does nothing") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE(w.controller.requestDeleteBudget(0));
    REQUIRE(w.display.deletions.size() == 1);

    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
    CHECK(w.display.decisions.size() == 1);

    CHECK_FALSE(w.controller.resolveDelete(DeleteChoice::Delete));

    CHECK(w.hasBudget("Misc"));
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("another action ends the pending decision") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    REQUIRE(w.controller.addExpense(S("1.00"), kDec5));  // an unrelated action that saves

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.hasBudget("Groceries"));
    CHECK(w.monthly() == 70000);
}

TEST_CASE("a new decision replaces the one still waiting") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
    REQUIRE_FALSE(w.controller.createBudget(S("Books"), S("700.00"), kDec1, kDec31));
    REQUIRE(w.display.decisions.size() == 2);

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.hasBudget("Books"));
    CHECK_FALSE(w.hasBudget("Groceries"));
}

TEST_CASE("a decision can be answered only once") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.budgetCount() == 2);
    CHECK(w.monthly() == 75000);  // raised once, not twice
}

// ---- Saving ----

TEST_CASE("asking writes nothing to the store and a saving answer writes the change") {
    TempDir tmp;
    BudgetStore store(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    IncomePlan plan;
    plan.monthlyIncomeCents = 150000;
    plan.bills.append({S("Rent"), 50000});
    REQUIRE(model.setIncomePlan(plan));
    REQUIRE(model.setMonthlyBudgetCents(70000));
    REQUIRE(model.addBudget({S("Misc"), 5000, kDec1, kDec31}));
    REQUIRE(store.save(model));

    const QString monthlySql = S("SELECT value FROM app_settings WHERE key = 'monthly_budget_cents'");
    const auto monthlyInFile = [&] {
        const QVector<QVariantList> rows = rawRows(tmp.path(), monthlySql);
        return rows.isEmpty() ? QString() : rows.at(0).at(0).toString();
    };
    const QString budgetsSql = S("SELECT COUNT(*) FROM budgets");
    REQUIRE(rawInt(tmp.path(), budgetsSql) == 1);
    REQUIRE(monthlyInFile() == S("70000"));

    REQUIRE_FALSE(controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
    CHECK(rawInt(tmp.path(), budgetsSql) == 1);
    CHECK(monthlyInFile() == S("70000"));

    CHECK(controller.resolveDecision(DecisionChoice::Right));
    CHECK(rawInt(tmp.path(), budgetsSql) == 2);
    CHECK(monthlyInFile() == S("75000"));
}

TEST_CASE("a decision answered with Go back or dismissed writes nothing to the store") {
    TempDir tmp;
    BudgetStore store(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    IncomePlan plan;
    plan.monthlyIncomeCents = 100000;
    plan.bills.append({S("Rent"), 30000});
    REQUIRE(model.setIncomePlan(plan));
    REQUIRE(model.setMonthlyBudgetCents(60000));
    REQUIRE(store.save(model));

    const QString monthlySql = S("SELECT value FROM app_settings WHERE key = 'monthly_budget_cents'");
    const auto monthlyInFile = [&] {
        const QVector<QVariantList> rows = rawRows(tmp.path(), monthlySql);
        return rows.isEmpty() ? QString() : rows.at(0).at(0).toString();
    };

    REQUIRE_FALSE(controller.saveMonthPlan(incomeEntry(S("1000"), {{S("Rent"), S("300")}}, S("800"))));
    CHECK_FALSE(controller.resolveDecision(DecisionChoice::Left));
    CHECK(monthlyInFile() == S("60000"));

    REQUIRE_FALSE(controller.saveMonthPlan(incomeEntry(S("1000"), {{S("Rent"), S("300")}}, S("800"))));
    CHECK_FALSE(controller.resolveDecision(DecisionChoice::Dismiss));
    CHECK(monthlyInFile() == S("60000"));
}

// ---- Scenario 6, once per budget per controller lifetime ----

namespace {
// Income student, Groceries $300.00 for December and Transport $100.00, monthly budget set.
void onceSeed(Wired &w) {
    w.standard();
    w.budget("Groceries", 30000, kDec1, kDec31);
    w.budget("Transport", 10000, kDec1, kDec31);
}
}  // namespace

TEST_CASE("scenario 6 once: after Cover from savings a later expense in that budget does not ask") {
    Wired w;
    onceSeed(w);
    REQUIRE_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));
    REQUIRE(w.asked().title == S("Groceries is $20.00 over"));
    REQUIRE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.groceries() == 32000);  // exactly $0.00 left
    w.quiet();

    CHECK(w.controller.addExpense(S("5.00"), kDec10, S("Groceries")));

    CHECK(w.display.decisions.empty());
    CHECK(w.expenseCount() == 2);
    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().first.contains(S("is $5.00 over")));
}

TEST_CASE("scenario 6 once: a dismissed question does not count, so the next one asks again") {
    Wired w;
    onceSeed(w);
    REQUIRE_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));
    REQUIRE_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));
    CHECK(w.expenseCount() == 0);
    w.quiet();

    CHECK_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));

    CHECK(w.asked().title == S("Groceries is $20.00 over"));
}

TEST_CASE("scenario 6 once: Leave it over counts, so going over again later does not ask") {
    Wired w;
    onceSeed(w);
    REQUIRE_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));
    REQUIRE(w.controller.resolveDecision(DecisionChoice::Left));
    REQUIRE(w.controller.updateExpense(0, S("100.00"), kDec5, S("Groceries")));  // back under
    w.quiet();

    CHECK(w.controller.updateExpense(0, S("320.00"), kDec5, S("Groceries")));  // over again

    CHECK(w.display.decisions.empty());
}

TEST_CASE("scenario 6 once: another budget still asks its own first time") {
    Wired w;
    onceSeed(w);
    REQUIRE_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));
    REQUIRE(w.controller.resolveDecision(DecisionChoice::Right));
    w.quiet();

    CHECK_FALSE(w.controller.addExpense(S("150.00"), kDec5, S("Transport")));

    CHECK(w.asked().title == S("Transport is $50.00 over"));
}

TEST_CASE("scenario 6 once: a fresh controller on the same model asks again (the accepted limit)") {
    Wired w;
    onceSeed(w);
    REQUIRE_FALSE(w.controller.addExpense(S("320.00"), kDec5, S("Groceries")));
    REQUIRE(w.controller.resolveDecision(DecisionChoice::Right));

    BudgetController restarted{w.model};
    FakeDisplay display;
    restarted.setDisplay(&display);
    display = FakeDisplay();

    CHECK_FALSE(restarted.addExpense(S("5.00"), kDec10, S("Groceries")));

    REQUIRE(display.decisions.size() == 1);
    CHECK(display.decisions.front().title == S("Groceries is $5.00 over"));
}

// ---- Round 3: combined plan changes, the duplicate-budget path, very long budgets ----

TEST_CASE("scenario 4: bills and the monthly budget raised together, Lower my budget keeps the shown savings") {
    Wired w;
    w.income(120000, 50000, 40000);  // savings $300.00

    CHECK_FALSE(w.controller.saveMonthPlan(
        incomeEntry(S("1200"), {{S("Rent"), S("500")}, {S("Phone"), S("100")}}, S("500"))));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This bill lowers your savings"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$100.00"));
    CHECK(p.leftLabel == S("Lower my budget"));
    CHECK(w.bills() == 50000);
    CHECK(w.monthly() == 40000);

    SUBCASE("Left lowers the monthly budget by the whole drop in savings") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.bills() == 60000);
        CHECK(w.monthly() == 30000);
        // Savings now equal the shown "before" amount: 1200 - 600 - 300 = $300.00.
        CHECK(w.incomeCents() - w.bills() - w.monthly() == 30000);
    }
    SUBCASE("Right saves the bills and the raised budget as typed") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.bills() == 60000);
        CHECK(w.monthly() == 50000);
    }
}

TEST_CASE("duplicate budget: updating the existing one past the monthly budget asks scenario 1") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    w.budget("Groceries", 30000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, kDec31));
    REQUIRE(w.display.conflicts.size() == 1);
    REQUIRE(w.display.decisions.empty());

    w.controller.resolveBudgetConflict(ConflictChoice::UpdateExisting);

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly budget"));
    CHECK(p.before == S("$300.00"));
    CHECK(p.after == S("$250.00"));
    CHECK(w.groceries() == 30000);  // nothing saved while asked
    CHECK(w.monthly() == 70000);

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.groceries() == 70000);
    CHECK(w.monthly() == 75000);
    CHECK(w.budgetCount() == 2);
}

TEST_CASE("duplicate budget: updating the existing one below what is spent asks scenario 7") {
    Wired w;
    w.standard();
    w.budget("Groceries", 30000, kDec1, kDec31);
    w.spend("250.00", kDec5, "Groceries");
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("200.00"), kDec1, kDec31));
    REQUIRE(w.display.conflicts.size() == 1);

    w.controller.resolveBudgetConflict(ConflictChoice::UpdateExisting);

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Groceries has already spent $250.00"));
    CHECK(p.before == S("$50.00"));
    CHECK(p.after == S("-$50.00"));
    CHECK(w.groceries() == 30000);

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.groceries() == 20000);
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("a budget that runs to the year 2999 is decided quickly and correctly") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    QElapsedTimer timer;
    timer.start();
    const bool created =
        w.controller.createBudget(S("Groceries"), S("700.00"), kDec1, QDate(2999, 12, 31));
    CHECK(timer.elapsed() < 2000);

    CHECK_FALSE(created);
    CHECK(w.asked().title == S("This goes over your monthly budget"));
    CHECK(w.asked().after == S("$250.00"));
    CHECK(timer.elapsed() < 2000);
}
