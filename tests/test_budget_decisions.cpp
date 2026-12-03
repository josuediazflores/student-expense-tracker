// Budget decisions: a change that would quietly cost the student something is explained
// before it is saved. The controller asks the display one question (askDecision), keeps the
// change pending, and resolveDecision carries out the answer. A fake display records every
// question. Left to budget means monthly money - fixed bills - the category budgets counted in
// a month; the plan questions follow it. A student with no monthly money is never asked about it.
//
// Standard seed: monthly money $1,500.00 and Rent $500.00, so $1,000.00 is there to budget.
//
// Plan questions ("no longer fit") look at today's calendar month. Cases that go through the
// controller build their budgets from QDate::currentDate(); the exact texts are checked by
// calling decidePlanChange with a fixed day.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDecisions.h"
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
const QDate kJan1(2027, 1, 1);
const QDate kJan31(2027, 1, 31);

// The real current month, for the plan questions the controller asks about today.
QDate thisMonthStart() {
    const QDate today = QDate::currentDate();
    return QDate(today.year(), today.month(), 1);
}
QDate thisMonthEnd() { return thisMonthStart().addMonths(1).addDays(-1); }

QString S(const char *text) { return QString::fromUtf8(text); }

// A controller on a fake display. Nothing is seeded; each test says what it needs.
struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Wired() { controller.setDisplay(&display); }

    // Forget everything shown so far, so a test sees only what its action does.
    void quiet() { display = FakeDisplay(); }

    // Monthly money (or none) and a Rent bill (none when rentCents is 0).
    void money(std::optional<qint64> moneyCents, qint64 rentCents) {
        IncomePlan plan;
        plan.monthlyMoneyCents = moneyCents;
        if (rentCents > 0) plan.bills.append({S("Rent"), rentCents});
        REQUIRE(model.setIncomePlan(plan));
        quiet();
    }
    void standard() { money(150000, 50000); }
    // The student answered the setup with bills but no monthly money.
    void noMoney() { money(std::nullopt, 50000); }

    void budget(const char *category, qint64 cents, const QDate &start, const QDate &end) {
        REQUIRE(model.addBudget({S(category), cents, start, end}));
        quiet();
    }
    // A budget for the real current month, so the plan questions (which use today) see it.
    void monthBudget(const char *category, qint64 cents) {
        budget(category, cents, thisMonthStart(), thisMonthEnd());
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
    qint64 bills() const { return model.incomePlan() ? model.incomePlan()->billsCents() : -1; }
    qint64 moneyCents() const {
        return model.incomePlan() && model.incomePlan()->monthlyMoneyCents
                   ? *model.incomePlan()->monthlyMoneyCents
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

MonthPlanEntry planEntry(const QString &money, const QVector<BillEntry> &bills) {
    MonthPlanEntry entry;
    entry.moneyText = money;
    entry.bills = bills;
    return entry;
}

const QVector<BillEntry> kRent500 = {{S("Rent"), S("500")}};

// A model for calling decidePlanChange directly: monthly money (or none), a Rent bill, and one
// Food budget for all of December.
BudgetModel decemberModel(std::optional<qint64> moneyCents, qint64 rentCents, qint64 foodCents) {
    BudgetModel model;
    IncomePlan plan;
    plan.monthlyMoneyCents = moneyCents;
    if (rentCents > 0) plan.bills.append({S("Rent"), rentCents});
    REQUIRE(model.setIncomePlan(plan));
    if (foodCents > 0) REQUIRE(model.addBudget({S("Food"), foodCents, kDec1, kDec31}));
    return model;
}
}  // namespace

// ---- Scenario 1: a category budget takes the categories past the monthly money ----

TEST_CASE("scenario 1: a new category budget past the monthly money asks before saving") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    CHECK_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly money"));
    CHECK(p.beforeLabel == S("Left to budget"));
    CHECK(p.before == S("$950.00"));
    CHECK(p.after == S("-$50.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.reason == S("Groceries would be $50 more than your monthly money has room for."));
    CHECK(p.fitAmount.isEmpty());  // only set once Go back is answered? no: it is on the prompt
    CHECK(p.leftLabel == S("Go back"));
    CHECK(p.rightLabel == S("Budget it anyway"));
    // Nothing was saved while the question is open.
    CHECK(w.budgetCount() == 1);
    CHECK(w.moneyCents() == 150000);
    CHECK(w.display.screens.empty());
}

TEST_CASE("scenario 1: the prompt carries the largest amount that fits the monthly money") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));
    // $1,000.00 to budget, $50.00 already used: $950.00 fits.
    CHECK(w.asked().fitAmount == S("950.00"));
}

TEST_CASE("scenario 1: Budget it anyway saves the budget and changes no monthly money") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.budgetCount() == 2);
    CHECK(w.groceries() == 100000);
    CHECK(w.moneyCents() == 150000);
    CHECK(w.bills() == 50000);
    CHECK(w.display.decisions.size() == 1);
}

TEST_CASE("scenario 1: Go back saves nothing and leaves the editor open with the fit") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));

    CHECK(w.asked().fitAmount == S("950.00"));
    CHECK(w.budgetCount() == 1);
    CHECK(w.moneyCents() == 150000);
}

TEST_CASE("scenario 1: Go back with nothing that fits says the monthly money is all used") {
    Wired w;
    w.standard();
    w.budget("Misc", 100000, kDec1, kDec31);  // uses all $1,000.00 there is to budget
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("100.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly money"));
    CHECK(p.before == S("$0.00"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.reason == S("Groceries would be $100 more than your monthly money has room for."));
    CHECK(p.fitAmount.isEmpty());  // nothing fits, so nothing to put back

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back() ==
          std::pair<QString, bool>(
              S("Your bills and other budgets already use all of your $1,500 monthly money."),
              false));
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("scenario 1: bills above the monthly money count in the gap, and nothing fits") {
    Wired w;
    w.money(100000, 150000);  // Rent alone is $500.00 over the monthly money
    CHECK_FALSE(w.controller.createBudget(S("Groceries"), S("50.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.before == S("-$500.00"));
    CHECK(p.after == S("-$550.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.reason == S("Groceries would be $550 more than your monthly money has room for."));
    CHECK(p.fitAmount.isEmpty());

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().first ==
          S("Your bills and other budgets already use all of your $1,000 monthly money."));
}

TEST_CASE("scenario 1: changing a category budget upward past the monthly money asks too") {
    Wired w;
    w.standard();
    w.budget("Food", 40000, kDec1, kDec31);
    w.budget("Groceries", 25000, kDec1, kDec31);  // 650 of 1,000, fits

    CHECK_FALSE(w.controller.updateBudget(1, S("Groceries"), S("700.00"), kDec1, kDec31));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly money"));
    CHECK(p.before == S("$350.00"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.reason == S("Groceries would be $100 more than your monthly money has room for."));
    CHECK(p.fitAmount == S("600.00"));
    CHECK(w.groceries() == 25000);  // not saved yet

    SUBCASE("Budget it anyway saves the new amount") {
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.groceries() == 70000);
        CHECK(w.moneyCents() == 150000);
    }
    SUBCASE("Go back saves nothing") {
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.groceries() == 25000);
    }
}

TEST_CASE("scenario 1: nothing is asked without monthly money or when the categories fit") {
    SUBCASE("a plan with bills but no monthly money") {
        Wired w;
        w.noMoney();
        CHECK(w.controller.createBudget(S("Groceries"), S("9000.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 900000);
    }
    SUBCASE("no plan at all") {
        Wired w;
        CHECK(w.controller.createBudget(S("Groceries"), S("9000.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("the categories use exactly what is left to budget") {
        Wired w;
        w.standard();
        w.budget("Food", 40000, kDec1, kDec31);
        CHECK(w.controller.createBudget(S("Groceries"), S("600.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 60000);
    }
    SUBCASE("the categories stay under it") {
        Wired w;
        w.standard();
        CHECK(w.controller.createBudget(S("Groceries"), S("300.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
    }
}

TEST_CASE("scenario 1: a budget already as far over the monthly money as before does not ask again") {
    SUBCASE("lowering a budget that is still over") {
        Wired w;
        w.standard();
        w.budget("Groceries", 120000, kDec1, kDec31);  // $200.00 over already
        CHECK(w.controller.updateBudget(0, S("Groceries"), S("1100.00"), kDec1, kDec31));
        CHECK(w.display.decisions.empty());
        CHECK(w.groceries() == 110000);
    }
    SUBCASE("changing only the dates of a budget that is over") {
        Wired w;
        w.standard();
        w.budget("Groceries", 120000, kDec1, kDec31);
        CHECK(w.controller.updateBudget(0, S("Groceries"), S("1200.00"), kDec1, kDec20));
        CHECK(w.display.decisions.empty());
    }
    SUBCASE("raising a budget that is over still asks, since it goes further below zero") {
        Wired w;
        w.standard();
        w.budget("Groceries", 120000, kDec1, kDec31);
        CHECK_FALSE(w.controller.updateBudget(0, S("Groceries"), S("1300.00"), kDec1, kDec31));
        CHECK(w.asked().title == S("This goes over your monthly money"));
        CHECK(w.asked().before == S("-$200.00"));
        CHECK(w.asked().after == S("-$300.00"));
    }
}

TEST_CASE("scenario 1: a budget that spans two months is judged by the worst month (monthly money)") {
    // Trip runs Nov 20 to Dec 10, so it counts in full in November and in December. Whichever
    // month is the worst, the gap is $150.00. Plain loops instead of sub-cases: each pass builds
    // its own setup and checks its answer.
    for (const bool novWorse : {false, true}) {
        for (const DecisionChoice choice : {DecisionChoice::Right, DecisionChoice::Left}) {
            Wired w;
            w.standard();  // $1,000.00 to budget
            w.budget("Food", novWorse ? 65000 : 60000, kNov1, kNov30);
            w.budget("Dorm", novWorse ? 60000 : 65000, kDec1, kDec31);

            CHECK_FALSE(w.controller.createBudget(S("Trip"), S("500.00"), kNov20, kDec10));

            const DecisionPrompt &p = w.asked();
            CHECK(p.title == S("This goes over your monthly money"));
            CHECK(p.before == S("$350.00"));
            CHECK(p.after == S("-$150.00"));
            CHECK(p.reason == S("Trip would be $150 more than your monthly money has room for."));

            if (choice == DecisionChoice::Right) {
                CHECK(w.controller.resolveDecision(DecisionChoice::Right));
                CHECK(w.hasBudget("Trip"));
                CHECK(w.moneyCents() == 150000);
            } else {
                CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
                CHECK(w.asked().fitAmount == S("350.00"));
                CHECK_FALSE(w.hasBudget("Trip"));
            }
        }
    }
}

TEST_CASE("scenario 1: another month's budgets do not count against this month's monthly money") {
    Wired w;
    w.standard();
    w.budget("Food", 90000, kJan1, kJan31);
    CHECK(w.controller.createBudget(S("Groceries"), S("900.00"), kDec1, kDec31));
    CHECK(w.display.decisions.empty());
}

TEST_CASE("duplicate budget: updating the existing one past the monthly money asks") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    w.budget("Groceries", 30000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));
    REQUIRE(w.display.conflicts.size() == 1);
    REQUIRE(w.display.decisions.empty());

    w.controller.resolveBudgetConflict(ConflictChoice::UpdateExisting);

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("This goes over your monthly money"));
    CHECK(p.before == S("$650.00"));
    CHECK(p.after == S("-$50.00"));
    CHECK(w.groceries() == 30000);  // nothing saved while asked

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.groceries() == 100000);
    CHECK(w.moneyCents() == 150000);
    CHECK(w.budgetCount() == 2);
}

TEST_CASE("a budget that runs to the year 2999 is decided quickly and correctly (monthly money)") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    QElapsedTimer timer;
    timer.start();
    const bool created =
        w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, QDate(2999, 12, 31));
    CHECK(timer.elapsed() < 2000);

    CHECK_FALSE(created);
    CHECK(w.asked().title == S("This goes over your monthly money"));
    CHECK(w.asked().before == S("$950.00"));
    CHECK(w.asked().after == S("-$50.00"));
    CHECK(timer.elapsed() < 2000);
}

// ---- Scenario 2: the plan no longer fits (decidePlanChange, exact texts) ----

TEST_CASE("plan: lowering the monthly money below the bills and budgets says your budgets no longer fit") {
    const BudgetModel before = decemberModel(150000, 50000, 60000);  // $400.00 left to budget
    const BudgetModel after = decemberModel(100000, 50000, 60000);   // -$100.00

    const auto decision = decidePlanChange(before, after, S("Saved."), kDec10);

    REQUIRE(decision.has_value());
    const DecisionPrompt &p = decision->prompt;
    CHECK(p.title == S("Your budgets no longer fit"));
    CHECK(p.beforeLabel == S("Left to budget"));
    CHECK(p.before == S("$400.00"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.reason ==
          S("Your bills and December budgets come to $100 more than your $1,000 monthly money."));
    CHECK(p.leftLabel == S("Go back"));
    CHECK(p.rightLabel == S("Save anyway"));
    CHECK_FALSE(decision->left.has_value());  // Go back saves nothing; the sheet stays open
    REQUIRE(decision->right.has_value());
    CHECK(decision->right->incomePlan()->monthlyMoneyCents == std::optional<qint64>(100000));
    CHECK(decision->savedMessage == S("Saved."));
}

TEST_CASE("plan: a new or higher bill that makes the month negative says your budgets no longer fit") {
    const BudgetModel before = decemberModel(150000, 50000, 60000);  // $400.00 left to budget
    const BudgetModel after = decemberModel(150000, 110000, 60000);  // -$200.00

    const auto decision = decidePlanChange(before, after, S("Saved."), kDec10);

    REQUIRE(decision.has_value());
    CHECK(decision->prompt.title == S("Your budgets no longer fit"));
    CHECK(decision->prompt.before == S("$400.00"));
    CHECK(decision->prompt.after == S("-$200.00"));
    CHECK(decision->prompt.reason ==
          S("Your bills and December budgets come to $200 more than your $1,500 monthly money."));
    REQUIRE(decision->right.has_value());
    CHECK(decision->right->incomePlan()->billsCents() == 110000);
}

TEST_CASE("plan: a first monthly money that does not fit shows Not set before (no longer fit)") {
    const BudgetModel after = decemberModel(100000, 50000, 60000);  // -$100.00

    SUBCASE("a plan with bills but no monthly money before") {
        const BudgetModel before = decemberModel(std::nullopt, 50000, 60000);
        const auto decision = decidePlanChange(before, after, S("Saved."), kDec10);
        REQUIRE(decision.has_value());
        CHECK(decision->prompt.title == S("Your budgets no longer fit"));
        CHECK(decision->prompt.before == S("Not set"));
        CHECK(decision->prompt.after == S("-$100.00"));
        CHECK(decision->prompt.afterIsNegative);
    }
    SUBCASE("no plan at all before") {
        BudgetModel before;
        REQUIRE(before.addBudget({S("Food"), 60000, kDec1, kDec31}));
        const auto decision = decidePlanChange(before, after, S("Saved."), kDec10);
        REQUIRE(decision.has_value());
        CHECK(decision->prompt.before == S("Not set"));
    }
}

TEST_CASE("plan: nothing is asked when the month still fits, is exactly zero, or has no monthly money (no longer fit)") {
    const BudgetModel before = decemberModel(150000, 50000, 60000);

    SUBCASE("it still fits") {
        CHECK_FALSE(decidePlanChange(before, decemberModel(130000, 50000, 60000), S("S"), kDec10)
                        .has_value());
    }
    SUBCASE("it comes to exactly zero") {
        CHECK_FALSE(decidePlanChange(before, decemberModel(110000, 50000, 60000), S("S"), kDec10)
                        .has_value());
    }
    SUBCASE("the monthly money is cleared") {
        CHECK_FALSE(
            decidePlanChange(before, decemberModel(std::nullopt, 50000, 60000), S("S"), kDec10)
                .has_value());
    }
    SUBCASE("a lower bill") {
        CHECK_FALSE(decidePlanChange(before, decemberModel(150000, 20000, 60000), S("S"), kDec10)
                        .has_value());
    }
    SUBCASE("saving the same plan again") {
        CHECK_FALSE(decidePlanChange(before, before, S("S"), kDec10).has_value());
    }
}

TEST_CASE("plan: nothing is asked when the month was already negative and did not get lower (no longer fit)") {
    const BudgetModel before = decemberModel(100000, 50000, 60000);  // already -$100.00

    SUBCASE("the monthly money goes up but is still short") {
        CHECK_FALSE(decidePlanChange(before, decemberModel(105000, 50000, 60000), S("S"), kDec10)
                        .has_value());
    }
    SUBCASE("a bill goes down but the month is still short") {
        CHECK_FALSE(decidePlanChange(before, decemberModel(100000, 40000, 60000), S("S"), kDec10)
                        .has_value());
    }
    SUBCASE("nothing changes") {
        CHECK_FALSE(decidePlanChange(before, before, S("S"), kDec10).has_value());
    }
    SUBCASE("it gets lower again, so it asks") {
        const auto decision =
            decidePlanChange(before, decemberModel(90000, 50000, 60000), S("S"), kDec10);
        REQUIRE(decision.has_value());
        CHECK(decision->prompt.before == S("-$100.00"));
        CHECK(decision->prompt.after == S("-$200.00"));
    }
}

TEST_CASE("plan: only today's month is judged, so a later month's budgets do not make it no longer fit") {
    BudgetModel before = decemberModel(150000, 50000, 60000);
    REQUIRE(before.addBudget({S("Trip"), 90000, kJan1, kJan31}));  // January alone would not fit
    BudgetModel after = decemberModel(100000, 50000, 60000);
    REQUIRE(after.addBudget({S("Trip"), 90000, kJan1, kJan31}));

    // December is -$100.00 after, so it asks about December, never January.
    const auto december = decidePlanChange(before, after, S("S"), kDec10);
    REQUIRE(december.has_value());
    CHECK(december->prompt.after == S("-$100.00"));
    CHECK(december->prompt.reason.contains(S("December budgets")));

    // From a day in January, January is today's month and is the one judged.
    const auto january = decidePlanChange(before, after, S("S"), QDate(2027, 1, 15));
    REQUIRE(january.has_value());
    CHECK(january->prompt.after == S("-$400.00"));
    CHECK(january->prompt.reason.contains(S("January budgets")));
}

// ---- Scenario 2 through the controller: the month sheet and the setup save ----

TEST_CASE("plan: the month sheet asks when the monthly money no longer fits and saves nothing yet") {
    Wired w;
    w.standard();
    w.monthBudget("Food", 60000);

    CHECK_FALSE(w.controller.saveMonthPlan(planEntry(S("1000"), kRent500)));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Your budgets no longer fit"));
    CHECK(p.before == S("$400.00"));
    CHECK(p.after == S("-$100.00"));
    CHECK(p.afterIsNegative);
    CHECK(p.reason == S("Your bills and %1 budgets come to $100 more than your $1,000 monthly money.")
                          .arg(QDate::currentDate().toString(S("MMMM"))));
    CHECK(p.leftLabel == S("Go back"));
    CHECK(p.rightLabel == S("Save anyway"));
    CHECK(w.moneyCents() == 150000);  // nothing saved yet
    CHECK(w.display.screens.empty());
}

TEST_CASE("plan: Save anyway saves the lower monthly money and Go back saves nothing (no longer fit)") {
    SUBCASE("Save anyway") {
        Wired w;
        w.standard();
        w.monthBudget("Food", 60000);
        REQUIRE_FALSE(w.controller.saveMonthPlan(planEntry(S("1000"), kRent500)));
        CHECK(w.controller.resolveDecision(DecisionChoice::Right));
        CHECK(w.moneyCents() == 100000);
        CHECK(w.display.messages.back() == std::pair<QString, bool>(S("Monthly plan saved."), false));
    }
    SUBCASE("Go back") {
        Wired w;
        w.standard();
        w.monthBudget("Food", 60000);
        REQUIRE_FALSE(w.controller.saveMonthPlan(planEntry(S("1000"), kRent500)));
        CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
        CHECK(w.moneyCents() == 150000);
        CHECK(w.bills() == 50000);
    }
}

TEST_CASE("plan: the first-run setup and a bill change ask the same no longer fit question") {
    Wired w;
    w.standard();
    w.monthBudget("Food", 60000);

    CHECK_FALSE(w.controller.saveIncomePlan(S("1500"), {{S("Rent"), S("1100")}}));

    const DecisionPrompt &p = w.asked();
    CHECK(p.title == S("Your budgets no longer fit"));
    CHECK(p.before == S("$400.00"));
    CHECK(p.after == S("-$200.00"));
    CHECK(w.bills() == 50000);  // not saved yet

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.bills() == 110000);
    CHECK(w.moneyCents() == 150000);
}

TEST_CASE("plan: a plan that still fits, or has no monthly money, saves without a question (no longer fit)") {
    SUBCASE("it still fits") {
        Wired w;
        w.standard();
        w.monthBudget("Food", 60000);
        CHECK(w.controller.saveMonthPlan(planEntry(S("1300"), kRent500)));
        CHECK(w.display.decisions.empty());
        CHECK(w.moneyCents() == 130000);
    }
    SUBCASE("the student has bills and no monthly money") {
        Wired w;
        w.noMoney();
        w.monthBudget("Food", 60000);
        CHECK(w.controller.saveIncomePlan(QString(), {{S("Phone"), S("5000")}}));
        CHECK(w.display.decisions.empty());
        CHECK(w.bills() == 500000);
    }
    SUBCASE("clearing the monthly money") {
        Wired w;
        w.standard();
        w.monthBudget("Food", 60000);
        CHECK(w.controller.saveMonthPlan(planEntry(QString(), kRent500)));
        CHECK(w.display.decisions.empty());
        CHECK(w.moneyCents() == -1);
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
    CHECK(p.rightLabel == S("Raise Groceries"));
    CHECK(p.reason.contains(S("$12.40")));
    CHECK(w.expenseCount() == 1);
    CHECK(w.groceries() == 10000);
    CHECK(w.display.screens.empty());
}

TEST_CASE("scenario 6: the right button is Raise Groceries with or without monthly money") {
    SUBCASE("with monthly money") {
        Wired w;
        w.standard();
        w.groceriesNearTheEdge();
        CHECK_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));
        CHECK(w.asked().rightLabel == S("Raise Groceries"));
    }
    SUBCASE("with bills and no monthly money") {
        Wired w;
        w.noMoney();
        w.groceriesNearTheEdge();
        CHECK_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));
        CHECK(w.asked().rightLabel == S("Raise Groceries"));
        CHECK(w.asked().leftLabel == S("Leave it over"));
    }
    SUBCASE("with no plan") {
        Wired w;
        w.groceriesNearTheEdge();
        CHECK_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));
        CHECK(w.asked().rightLabel == S("Raise Groceries"));
    }
}

TEST_CASE("scenario 6: Leave it over saves the expense and leaves every budget alone") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Left));

    CHECK(w.expenseCount() == 2);
    CHECK(w.groceries() == 10000);
    CHECK(w.moneyCents() == 150000);
}

TEST_CASE("scenario 6: Raise Groceries saves the expense and raises only Groceries, not the monthly money") {
    Wired w;
    w.standard();
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.expenseCount() == 2);
    CHECK(w.groceries() == 11240);
    CHECK(w.moneyCents() == 150000);
    CHECK(w.bills() == 50000);
}

TEST_CASE("scenario 6: with no monthly money only the category is raised") {
    Wired w;
    w.noMoney();
    w.groceriesNearTheEdge();
    REQUIRE_FALSE(w.controller.addExpense(S("20.40"), kDec10, S("Groceries")));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.groceries() == 11240);
    CHECK(w.moneyCents() == -1);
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
    CHECK(w.moneyCents() == 150000);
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
    CHECK(p.rightLabel == S("Raise Groceries"));
    CHECK(w.model.totalSpendingCents() == 9200);  // not saved yet

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.model.totalSpendingCents() == 11240);
    CHECK(w.groceries() == 11240);
    CHECK(w.moneyCents() == 150000);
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

// ---- Answering: dismiss, nothing pending, stale data, one question at a time ----

TEST_CASE("dismissing the sheet changes nothing and answers false") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));

    CHECK(w.budgetCount() == 1);
    CHECK(w.moneyCents() == 150000);
    // The question is closed: a late answer does nothing either.
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("an answer with nothing pending does nothing and answers false") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Dismiss));

    CHECK(w.budgetCount() == 1);
    CHECK(w.moneyCents() == 150000);
}

TEST_CASE("an answer after the data changed meanwhile says nothing was changed") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    // Something else changes the data straight on the model while the sheet is open.
    REQUIRE(w.model.addExpense(S("1.00"), kDec5, S("Misc")));

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));

    REQUIRE_FALSE(w.display.messages.empty());
    CHECK(w.display.messages.back().first == S("Nothing was changed."));
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("a pending delete question is replaced by a decision, so answering the delete does nothing") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE(w.controller.requestDeleteBudget(0));
    REQUIRE(w.display.deletions.size() == 1);

    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));
    CHECK(w.display.decisions.size() == 1);

    CHECK_FALSE(w.controller.resolveDelete(DeleteChoice::Delete));

    CHECK(w.hasBudget("Misc"));
    CHECK(w.budgetCount() == 1);
}

TEST_CASE("another action ends the pending decision") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    REQUIRE(w.controller.addExpense(S("1.00"), kDec5));  // an unrelated action that saves

    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.hasBudget("Groceries"));
}

TEST_CASE("a new decision replaces the one still waiting") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));
    REQUIRE_FALSE(w.controller.createBudget(S("Books"), S("1000.00"), kDec1, kDec31));
    REQUIRE(w.display.decisions.size() == 2);

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.hasBudget("Books"));
    CHECK_FALSE(w.hasBudget("Groceries"));
}

TEST_CASE("a decision can be answered only once") {
    Wired w;
    w.standard();
    w.budget("Misc", 5000, kDec1, kDec31);
    REQUIRE_FALSE(w.controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));

    CHECK(w.controller.resolveDecision(DecisionChoice::Right));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Right));

    CHECK(w.budgetCount() == 2);  // saved once, not twice
}

// ---- Saving ----

TEST_CASE("asking writes nothing to the store and a saving answer writes the change (monthly money)") {
    TempDir tmp;
    BudgetStore store(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    IncomePlan plan;
    plan.monthlyMoneyCents = 150000;
    plan.bills.append({S("Rent"), 50000});
    REQUIRE(model.setIncomePlan(plan));
    REQUIRE(model.addBudget({S("Misc"), 5000, kDec1, kDec31}));
    REQUIRE(store.save(model));

    const QString budgetsSql = S("SELECT COUNT(*) FROM budgets");
    const QString moneySql = S("SELECT monthly_income_cents FROM income_plan");
    REQUIRE(rawInt(tmp.path(), budgetsSql) == 1);
    REQUIRE(rawInt(tmp.path(), moneySql) == 150000);

    REQUIRE_FALSE(controller.createBudget(S("Groceries"), S("1000.00"), kDec1, kDec31));
    CHECK(rawInt(tmp.path(), budgetsSql) == 1);
    CHECK(rawInt(tmp.path(), moneySql) == 150000);

    CHECK(controller.resolveDecision(DecisionChoice::Right));
    CHECK(rawInt(tmp.path(), budgetsSql) == 2);
    CHECK(rawInt(tmp.path(), moneySql) == 150000);  // Budget it anyway leaves the money alone
}

TEST_CASE("a no longer fit question answered with Go back or dismissed writes nothing to the store") {
    TempDir tmp;
    BudgetStore store(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    IncomePlan plan;
    plan.monthlyMoneyCents = 100000;
    plan.bills.append({S("Rent"), 30000});
    REQUIRE(model.setIncomePlan(plan));
    REQUIRE(model.addBudget({S("Food"), 60000, thisMonthStart(), thisMonthEnd()}));
    REQUIRE(store.save(model));

    const QString moneySql = S("SELECT monthly_income_cents FROM income_plan");
    REQUIRE(rawInt(tmp.path(), moneySql) == 100000);

    // $500 money - $300 rent - $600 food: negative, so it asks.
    REQUIRE_FALSE(controller.saveMonthPlan(planEntry(S("500"), {{S("Rent"), S("300")}})));
    CHECK_FALSE(controller.resolveDecision(DecisionChoice::Left));
    CHECK(rawInt(tmp.path(), moneySql) == 100000);

    REQUIRE_FALSE(controller.saveMonthPlan(planEntry(S("500"), {{S("Rent"), S("300")}})));
    CHECK_FALSE(controller.resolveDecision(DecisionChoice::Dismiss));
    CHECK(rawInt(tmp.path(), moneySql) == 100000);

    REQUIRE_FALSE(controller.saveMonthPlan(planEntry(S("500"), {{S("Rent"), S("300")}})));
    CHECK(controller.resolveDecision(DecisionChoice::Right));
    CHECK(rawInt(tmp.path(), moneySql) == 50000);
}

// ---- Scenario 6, once per budget per controller lifetime ----

namespace {
// Monthly money student, Groceries $300.00 for December and Transport $100.00.
void onceSeed(Wired &w) {
    w.standard();
    w.budget("Groceries", 30000, kDec1, kDec31);
    w.budget("Transport", 10000, kDec1, kDec31);
}
}  // namespace

TEST_CASE("scenario 6 once: after Raise Groceries a later expense in that budget does not ask") {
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
