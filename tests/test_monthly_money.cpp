// One monthly amount and the left-to-budget formula:
//   left to budget = monthly money - every fixed bill - every category budget counted in the month.
// The formula through buildBudgetMonth and the controller's screens, the month sheet's live
// preview, and saving and reloading the one amount. Cases that need "today" pass a fixed day;
// Home's screen() only knows the real calendar month, so those cases build their budgets from
// QDate::currentDate().
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "BudgetSummary.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>

#include <limits>
#include <memory>
#include <optional>

using namespace persistence_test;

namespace {
const QDate kToday(2026, 12, 16);
const qint64 kMax = std::numeric_limits<qint64>::max();
// " − " with the real minus sign (U+2212) and a space each side.
const QString kMinus = QString::fromUtf8(" \xE2\x88\x92 ");

QDate d(int year, int month, int day) { return QDate(year, month, day); }

void addBudget(BudgetModel &model, const QString &category, qint64 cents, const QDate &start,
               const QDate &end) {
    QString error;
    REQUIRE_MESSAGE(model.addBudget({category, cents, start, end}, &error), error.toStdString());
}

void addExpense(BudgetModel &model, const QString &amount, const QDate &date,
                const QString &category = QString()) {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(amount, date, category, &error), error.toStdString());
}

void setPlan(BudgetModel &model, std::optional<qint64> money, QVector<FixedBill> bills = {}) {
    IncomePlan plan;
    plan.monthlyMoneyCents = money;
    plan.bills = bills;
    QString error;
    REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
}

// A controller on a fake display, with an optional store, the way the app wires them.
struct App {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    App() { open(); }

    void open() {
        store.reset();
        model = BudgetModel();
        display = FakeDisplay();
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }

    const std::pair<QString, bool> &lastMessage() const { return display.messages.back(); }
    size_t messageCount() const { return display.messages.size(); }
};

MonthPlanEntry entry(const QString &money, const QVector<BillEntry> &bills = {}) {
    MonthPlanEntry e;
    e.moneyText = money;
    e.bills = bills;
    return e;
}

// December 2026: money $1,200, Rent $650, Food $300 and Fun $200 budgeted: $50.00 left.
struct December {
    BudgetModel model;
    BudgetController controller{model};

    December() {
        setPlan(model, 120000, {{"Rent", 65000}});
        addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
        addBudget(model, "Fun", 20000, d(2026, 12, 1), d(2026, 12, 31));
    }
    BudgetMonthScreen screen(int year = 2026, int month = 12, const QDate &today = kToday) {
        return controller.budgetMonthScreen(year, month, today);
    }
};

QDate monthStart() {
    const QDate today = QDate::currentDate();
    return QDate(today.year(), today.month(), 1);
}
QDate monthEnd() { return monthStart().addMonths(1).addDays(-1); }
}  // namespace

TEST_SUITE("monthly money") {

// ---- the formula ----

TEST_CASE("left to budget is monthly money minus bills minus the month's category budgets") {
    BudgetModel model;
    setPlan(model, 120000, {{"Rent", 65000}});
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fun", 10000, d(2026, 12, 5), d(2026, 12, 20));
    addBudget(model, "Old", 99999, d(2026, 10, 1), d(2026, 10, 31));  // not in December
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK(summary.assignedCents == 40000);
    CHECK(summary.billsCents == 65000);
    REQUIRE(summary.monthlyMoneyCents.has_value());
    CHECK(*summary.monthlyMoneyCents == 120000);
    REQUIRE(summary.leftToBudgetCents.has_value());
    CHECK(*summary.leftToBudgetCents == 15000);
}

TEST_CASE("left to budget does not move with spending; remaining is budgeted minus spent") {
    BudgetModel model;
    setPlan(model, 120000, {{"Rent", 65000}});
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(model, "100", d(2026, 12, 3), "Food");
    addExpense(model, "20", d(2026, 12, 4));  // uncategorized spending counts as spent too
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK(summary.spentCents == 12000);
    CHECK(summary.remainingCents == 18000);  // 30000 budgeted - 12000 spent
    REQUIRE(summary.leftToBudgetCents.has_value());
    CHECK(*summary.leftToBudgetCents == 25000);
}

TEST_CASE("a budget across two months counts in full in both months' left to budget") {
    BudgetModel model;
    setPlan(model, 100000, {{"Rent", 20000}});
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));
    addBudget(model, "Food", 5000, d(2026, 12, 1), d(2026, 12, 31));

    const BudgetMonthSummary nov = buildBudgetMonth(model, 2026, 11, kToday);
    const BudgetMonthSummary dec = buildBudgetMonth(model, 2026, 12, kToday);
    const BudgetMonthSummary jan = buildBudgetMonth(model, 2027, 1, kToday);
    const BudgetMonthSummary feb = buildBudgetMonth(model, 2027, 2, kToday);
    REQUIRE(nov.leftToBudgetCents.has_value());
    REQUIRE(dec.leftToBudgetCents.has_value());
    REQUIRE(jan.leftToBudgetCents.has_value());
    REQUIRE(feb.leftToBudgetCents.has_value());
    CHECK(*nov.leftToBudgetCents == -10000);  // 100000 - 20000 - 90000
    CHECK(*dec.leftToBudgetCents == -15000);  // 100000 - 20000 - 90000 - 5000
    CHECK(*jan.leftToBudgetCents == -10000);
    CHECK(*feb.leftToBudgetCents == 80000);   // the budget has ended: just money - bills
}

TEST_CASE("no monthly money leaves left to budget empty, whether or not there are bills") {
    SUBCASE("no plan at all") {
        BudgetModel model;
        addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
        const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
        CHECK_FALSE(summary.monthlyMoneyCents.has_value());
        CHECK_FALSE(summary.leftToBudgetCents.has_value());
        CHECK(summary.billsCents == 0);
        CHECK(summary.assignedCents == 30000);
        CHECK(summary.remainingCents == 30000);
    }
    SUBCASE("bills only") {
        BudgetModel model;
        setPlan(model, std::nullopt, {{"Rent", 65000}});
        const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
        CHECK_FALSE(summary.monthlyMoneyCents.has_value());
        CHECK_FALSE(summary.leftToBudgetCents.has_value());
        CHECK(summary.billsCents == 65000);
    }
    SUBCASE("a skipped setup") {
        BudgetModel model;
        setPlan(model, std::nullopt);
        const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
        CHECK_FALSE(summary.monthlyMoneyCents.has_value());
        CHECK_FALSE(summary.leftToBudgetCents.has_value());
        CHECK(summary.billsCents == 0);
    }
}

TEST_CASE("monthly money of $0 with bills is negative and says it is over your monthly money") {
    BudgetModel model;
    setPlan(model, 0, {{"Rent", 65000}});
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.monthlyMoneyCents.has_value());
    CHECK(*summary.monthlyMoneyCents == 0);
    REQUIRE(summary.leftToBudgetCents.has_value());
    CHECK(*summary.leftToBudgetCents == -65000);

    BudgetController controller(model);
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    CHECK(screen.monthlyMoney == "$0.00");
    CHECK(screen.leftToBudget == "-$650.00");
    CHECK(screen.leftToBudgetLine == "$650.00 over your monthly money");
    CHECK(screen.leftToBudgetNegative);
}

TEST_CASE("left to budget of exactly zero says $0.00 left to budget, not over") {
    December dec;
    addBudget(dec.model, "Rent share", 5000, d(2026, 12, 10), d(2026, 12, 20));  // uses the $50
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.leftToBudget == "$0.00");
    CHECK(screen.leftToBudgetLine == "$0.00 left to budget");
    CHECK_FALSE(screen.leftToBudgetNegative);
}

TEST_CASE("amounts near the qint64 limit give exact left-to-budget text, with no overflow") {
    SUBCASE("money and bills at the limit, budgets of $90 quadrillion") {
        BudgetModel model;
        setPlan(model, kMax, {{"Rent", kMax}});
        addBudget(model, "Food", 5000000000000000000LL, d(2026, 12, 1), d(2026, 12, 31));
        addBudget(model, "Fun", 4000000000000000000LL, d(2026, 12, 1), d(2026, 12, 31));
        BudgetController controller(model);
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
        CHECK(screen.budgeted == "$90,000,000,000,000,000.00");
        CHECK(screen.leftToBudget == "-$90,000,000,000,000,000.00");
        CHECK(screen.leftToBudgetLine == "$90,000,000,000,000,000.00 over your monthly money");
        CHECK(screen.leftToBudgetNegative);
    }
    SUBCASE("no money, bills and a budget both at the limit: the shortfall is twice the limit") {
        BudgetModel model;
        setPlan(model, 0, {{"Rent", kMax}});
        addBudget(model, "Food", kMax, d(2026, 12, 1), d(2026, 12, 31));
        const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
        REQUIRE(summary.leftToBudgetCents.has_value());
        CHECK(summary.leftToBudgetCents->toString() == "-18446744073709551614");
        BudgetController controller(model);
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
        CHECK(screen.leftToBudget == "-$184,467,440,737,095,516.14");
        CHECK(screen.leftToBudgetLine == "$184,467,440,737,095,516.14 over your monthly money");
    }
    SUBCASE("money at the limit and nothing else") {
        BudgetModel model;
        setPlan(model, kMax);
        BudgetController controller(model);
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
        CHECK(screen.monthlyMoney == "$92,233,720,368,547,758.07");
        CHECK(screen.leftToBudget == "$92,233,720,368,547,758.07");
        CHECK_FALSE(screen.leftToBudgetNegative);
    }
}

// ---- the month screen (Budgets tab) ----

TEST_CASE("month screen: budgeted, left of, monthly money and left to budget texts") {
    December dec;
    addExpense(dec.model, "32.50", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();

    CHECK(screen.budgeted == "$500.00");
    CHECK(screen.leftOf == "of $500.00 budgeted");
    CHECK(screen.spent == "$32.50");
    CHECK(screen.leftToSpend == "$467.50");
    CHECK(screen.leftToSpendLabel == "Left to spend");
    CHECK(screen.spentFraction == doctest::Approx(32.5 / 500));
    CHECK_FALSE(screen.overBudget);
    CHECK(screen.status == BudgetStatus::OnTrack);
    CHECK(screen.monthlyMoney == "$1,200.00");
    CHECK(screen.fixedBills == "$650.00");
    CHECK(screen.leftToBudget == "$50.00");
    CHECK(screen.leftToBudgetLine == "$50.00 left to budget");
    CHECK_FALSE(screen.leftToBudgetNegative);
    CHECK(screen.hasPlan);
}

TEST_CASE("month screen: over the monthly money is negative and says so plainly") {
    December dec;
    addBudget(dec.model, "Trip", 9000, d(2026, 12, 20), d(2026, 12, 25));  // 590 + 650 vs 1200
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.budgeted == "$590.00");
    CHECK(screen.leftToBudget == "-$40.00");
    CHECK(screen.leftToBudgetLine == "$40.00 over your monthly money");
    CHECK(screen.leftToBudgetNegative);
}

TEST_CASE("month screen: over budget means spent is more than budgeted") {
    December dec;
    addExpense(dec.model, "520", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.overBudget);
    CHECK(screen.leftToSpend == "$20.00");
    CHECK(screen.leftToSpendLabel == "Over budget");
    CHECK(screen.status == BudgetStatus::Over);
    CHECK(screen.paceLine == "You're over for this month.");
    CHECK(screen.spentFraction == doctest::Approx(1.0));
}

TEST_CASE("month screen: no monthly money leaves its three texts empty") {
    BudgetModel model;
    setPlan(model, std::nullopt, {{"Rent", 65000}});
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    BudgetController controller(model);
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);

    CHECK(screen.monthlyMoney.isEmpty());
    CHECK(screen.leftToBudget.isEmpty());
    CHECK(screen.leftToBudgetLine.isEmpty());
    CHECK_FALSE(screen.leftToBudgetNegative);
    CHECK(screen.fixedBills == "$650.00");
    CHECK(screen.budgeted == "$300.00");
    CHECK(screen.hasPlan);  // bills count as a plan
}

TEST_CASE("month screen: hasPlan is true with monthly money or bills, false for nothing or a skip") {
    BudgetModel none;
    CHECK_FALSE(BudgetController(none).budgetMonthScreen(2026, 12, kToday).hasPlan);

    BudgetModel skipped;
    setPlan(skipped, std::nullopt);
    CHECK_FALSE(BudgetController(skipped).budgetMonthScreen(2026, 12, kToday).hasPlan);

    BudgetModel moneyOnly;
    setPlan(moneyOnly, 50000);
    const BudgetMonthScreen screen = BudgetController(moneyOnly).budgetMonthScreen(2026, 12, kToday);
    CHECK(screen.hasPlan);
    CHECK(screen.fixedBills.isEmpty());
    CHECK(screen.leftToBudget == "$500.00");

    BudgetModel billsOnly;
    setPlan(billsOnly, std::nullopt, {{"Phone", 4000}});
    CHECK(BudgetController(billsOnly).budgetMonthScreen(2026, 12, kToday).hasPlan);
}

TEST_CASE("month screen: a budget across two months counts in full in each month's screen") {
    BudgetModel model;
    setPlan(model, 100000, {{"Rent", 20000}});
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));
    BudgetController controller(model);
    for (const int month : {11, 12}) {
        CAPTURE(month);
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, month, kToday);
        CHECK(screen.budgeted == "$900.00");
        CHECK(screen.leftToBudget == "-$100.00");
        CHECK(screen.leftToBudgetLine == "$100.00 over your monthly money");
    }
    const BudgetMonthScreen jan = controller.budgetMonthScreen(2027, 1, kToday);
    CHECK(jan.leftToBudget == "-$100.00");
    const BudgetMonthScreen feb = controller.budgetMonthScreen(2027, 2, kToday);
    CHECK(feb.budgeted == "$0.00");
    CHECK(feb.leftToBudget == "$800.00");
}

TEST_CASE("month screen: pace line asks for a budget in the current month with nothing budgeted") {
    BudgetModel model;
    setPlan(model, 120000);
    BudgetController controller(model);
    CHECK(controller.budgetMonthScreen(2026, 12, kToday).paceLine ==
          "Add a budget to start tracking");
    CHECK(controller.budgetMonthScreen(2026, 12, kToday).budgeted == "$0.00");
    CHECK(controller.budgetMonthScreen(2026, 12, kToday).leftOf == "of $0.00 budgeted");
    // Past and future months keep their own lines.
    CHECK(controller.budgetMonthScreen(2026, 11, kToday).paceLine == "Final");
    CHECK(controller.budgetMonthScreen(2027, 1, kToday).paceLine == "Starts Jan 1");
}

TEST_CASE("month screen: the per-day line spreads what is left of the budgeted total") {
    December dec;
    addExpense(dec.model, "32.50", d(2026, 12, 5), "Food");
    // $467.50 left of $500.00 budgeted, over 16 days: $29.21875, rounded down to the cent.
    CHECK(dec.screen().paceLine == "That's $29.21/day for the next 16 days.");
}

// ---- Home's hero ----

TEST_CASE("home screen: left to budget is for today's calendar month") {
    BudgetModel model;
    setPlan(model, 120000, {{"Rent", 65000}});
    addBudget(model, "Food", 30000, monthStart(), monthEnd());
    addBudget(model, "Fun", 20000, monthStart(), monthEnd());
    addBudget(model, "Last month", 99999, monthStart().addMonths(-1), monthStart().addDays(-1));
    const BudgetScreen screen = BudgetController(model).screen();

    CHECK(screen.monthlyMoney == "$1,200.00");
    CHECK(screen.leftToBudget == "$50.00");
    CHECK(screen.leftToBudgetLine == "$50.00 left to budget this month");
    CHECK_FALSE(screen.leftToBudgetNegative);
    CHECK_FALSE(screen.billsExceedMoney);
}

TEST_CASE("home screen: negative left to budget says over your monthly money") {
    BudgetModel model;
    setPlan(model, 120000, {{"Rent", 65000}});
    addBudget(model, "Food", 30000, monthStart(), monthEnd());
    addBudget(model, "Fun", 29000, monthStart(), monthEnd());  // 590 + 650 vs 1200
    const BudgetScreen screen = BudgetController(model).screen();
    CHECK(screen.leftToBudget == "-$40.00");
    CHECK(screen.leftToBudgetLine == "$40.00 over your monthly money");
    CHECK(screen.leftToBudgetNegative);
}

TEST_CASE("home screen: bills above the monthly money are flagged and left to budget is negative") {
    BudgetModel model;
    setPlan(model, 50000, {{"Rent", 65000}});
    const BudgetScreen screen = BudgetController(model).screen();
    CHECK(screen.monthlyMoney == "$500.00");
    CHECK(screen.billsExceedMoney);
    CHECK(screen.leftToBudget == "-$150.00");
}

TEST_CASE("home screen: no monthly money leaves the left-to-budget texts empty") {
    BudgetModel model;
    addBudget(model, "Food", 30000, monthStart(), monthEnd());
    BudgetScreen screen = BudgetController(model).screen();
    CHECK(screen.monthlyMoney.isEmpty());
    CHECK(screen.leftToBudget.isEmpty());
    CHECK(screen.leftToBudgetLine.isEmpty());
    CHECK_FALSE(screen.leftToBudgetNegative);

    setPlan(model, std::nullopt, {{"Rent", 65000}});
    screen = BudgetController(model).screen();
    CHECK(screen.leftToBudget.isEmpty());
    CHECK(screen.leftToBudgetLine.isEmpty());
    CHECK(screen.monthlyBills == "$650.00");
}

// ---- the month sheet's live line ----

TEST_CASE("preview: the line and the detail spell out money, bills and the month's budgets") {
    December dec;  // Food $300 + Fun $200 budgeted in December
    const LeftToBudgetPreview preview =
        dec.controller.previewLeftToBudget("1200", {{"Rent", "650"}}, 2026, 12);
    CHECK(preview.line == "$50.00 left to budget");
    CHECK(preview.detail ==
          "$1,200.00" + kMinus + "$650.00 in bills" + kMinus + "$500.00 in December budgets");
    CHECK_FALSE(preview.negative);
}

TEST_CASE("preview: uses what is typed, not what is saved") {
    December dec;  // saved plan is $1,200 and Rent $650
    const LeftToBudgetPreview preview =
        dec.controller.previewLeftToBudget("2000.50", {{"Rent", "700"}, {"Phone", "45.25"}}, 2026, 12);
    CHECK(preview.line == "$755.25 left to budget");
    CHECK(preview.detail == "$2,000.50" + kMinus + "$745.25 in bills" + kMinus +
                                "$500.00 in December budgets");
    // Nothing was saved by asking.
    REQUIRE(dec.model.incomePlan().has_value());
    CHECK(dec.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
}

TEST_CASE("preview: negative says over your monthly money and marks the line negative") {
    December dec;
    const LeftToBudgetPreview preview =
        dec.controller.previewLeftToBudget("1000", {{"Rent", "650"}}, 2026, 12);
    CHECK(preview.line == "$150.00 over your monthly money");
    CHECK(preview.detail ==
          "$1,000.00" + kMinus + "$650.00 in bills" + kMinus + "$500.00 in December budgets");
    CHECK(preview.negative);
}

TEST_CASE("preview: exactly zero is $0.00 left to budget, not negative") {
    December dec;
    const LeftToBudgetPreview preview =
        dec.controller.previewLeftToBudget("1150", {{"Rent", "650"}}, 2026, 12);
    CHECK(preview.line == "$0.00 left to budget");
    CHECK_FALSE(preview.negative);
}

TEST_CASE("preview: the bills part is left out without bills, and a bill with no amount is no bill") {
    December dec;
    const QString expected = "$1,200.00" + kMinus + "$500.00 in December budgets";
    LeftToBudgetPreview none = dec.controller.previewLeftToBudget("1200", {}, 2026, 12);
    CHECK(none.line == "$700.00 left to budget");
    CHECK(none.detail == expected);

    LeftToBudgetPreview blank =
        dec.controller.previewLeftToBudget("1200", {{"Rent", ""}, {"Phone", "   "}}, 2026, 12);
    CHECK(blank.line == "$700.00 left to budget");
    CHECK(blank.detail == expected);

    LeftToBudgetPreview mixed =
        dec.controller.previewLeftToBudget("1200", {{"Rent", "650"}, {"Phone", ""}}, 2026, 12);
    CHECK(mixed.line == "$50.00 left to budget");
}

TEST_CASE("preview: it is for the month the sheet was opened for, named in the detail") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));
    const LeftToBudgetPreview jan = controller.previewLeftToBudget("1000", {{"Rent", "200"}}, 2027, 1);
    CHECK(jan.line == "$100.00 over your monthly money");
    CHECK(jan.detail == "$1,000.00" + kMinus + "$200.00 in bills" + kMinus +
                            "$900.00 in January budgets");
    const LeftToBudgetPreview feb = controller.previewLeftToBudget("1000", {{"Rent", "200"}}, 2027, 2);
    CHECK(feb.line == "$800.00 left to budget");
    CHECK(feb.detail == "$1,000.00" + kMinus + "$200.00 in bills" + kMinus +
                            "$0.00 in February budgets");
}

TEST_CASE("preview: empty when the amount is empty, does not parse, or a bill amount does not parse") {
    December dec;
    for (const QString &bad : {QString(""), QString("   "), QString("abc"), QString("12.345")}) {
        CAPTURE(bad);
        const LeftToBudgetPreview preview =
            dec.controller.previewLeftToBudget(bad, {{"Rent", "650"}}, 2026, 12);
        CHECK(preview.line.isEmpty());
        CHECK(preview.detail.isEmpty());
        CHECK_FALSE(preview.negative);
    }
    for (const QString &bad : {QString("abc"), QString("12.345")}) {
        CAPTURE(bad);
        const LeftToBudgetPreview preview =
            dec.controller.previewLeftToBudget("1200", {{"Rent", bad}}, 2026, 12);
        CHECK(preview.line.isEmpty());
        CHECK(preview.detail.isEmpty());
        CHECK_FALSE(preview.negative);
    }
}

TEST_CASE("preview: near-limit typed amounts give the exact line") {
    BudgetModel model;
    BudgetController controller(model);
    const LeftToBudgetPreview preview = controller.previewLeftToBudget(
        "92233720368547758.07", {{"Rent", "92233720368547758.07"}}, 2026, 12);
    CHECK(preview.line == "$0.00 left to budget");
    CHECK_FALSE(preview.negative);
}

// ---- saving the one amount ----

TEST_CASE("monthly money: the month sheet saves one amount and the bills together") {
    App app;
    CHECK(app.controller.needsIncomeSetup());
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}, {"Phone", "45.50"}})));
    CHECK(app.lastMessage() == std::pair<QString, bool>("Monthly plan saved.", false));
    CHECK_FALSE(app.controller.needsIncomeSetup());

    REQUIRE(app.model.incomePlan().has_value());
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->billsCents() == 69550);
    CHECK(app.model.incomePlan()->bills.size() == 2);

    app.open();
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->bills.size() == 2);
    CHECK_FALSE(app.controller.needsIncomeSetup());
}

TEST_CASE("monthly money: an empty amount saves no monthly money but still saves the bills") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}})));
    REQUIRE(app.controller.saveMonthPlan(entry("", {{"Rent", "650"}})));
    REQUIRE(app.model.incomePlan().has_value());
    CHECK_FALSE(app.model.incomePlan()->monthlyMoneyCents.has_value());
    CHECK(app.model.incomePlan()->billsCents() == 65000);
    app.open();
    CHECK_FALSE(app.model.incomePlan()->monthlyMoneyCents.has_value());
    CHECK(app.controller.monthPlanForm().monthlyMoney.isEmpty());

    // Nothing typed at all still counts as answering the setup.
    App blank;
    REQUIRE(blank.controller.saveMonthPlan(entry("")));
    CHECK_FALSE(blank.controller.needsIncomeSetup());
}

TEST_CASE("monthly money: a bad amount saves nothing and the error names Monthly money") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}})));
    const size_t before = app.messageCount();

    CHECK_FALSE(app.controller.saveMonthPlan(entry("12.345", {{"Gym", "30"}})));
    REQUIRE(app.messageCount() > before);
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Monthly money must be in whole cents.", true));
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    REQUIRE(app.model.incomePlan()->bills.size() == 1);
    CHECK(app.model.incomePlan()->bills.at(0).name == "Rent");

    for (const QString &bad : {QString("abc"), QString("-5")}) {
        CAPTURE(bad);
        CHECK_FALSE(app.controller.saveMonthPlan(entry(bad, {{"Gym", "30"}})));
        CHECK(app.lastMessage().second);
        CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    }
    app.open();
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->bills.size() == 1);
}

TEST_CASE("monthly money: a failed first save does not count as answering the setup") {
    App app;
    CHECK_FALSE(app.controller.saveMonthPlan(entry("abc")));
    CHECK(app.controller.needsIncomeSetup());
    CHECK_FALSE(app.model.incomePlan().has_value());
}

TEST_CASE("monthly money: the saved amount fills the form again as plain dollars") {
    App app;
    CHECK(app.controller.monthPlanForm().monthlyMoney.isEmpty());
    CHECK(app.controller.monthPlanForm().bills.isEmpty());

    REQUIRE(app.controller.saveMonthPlan(entry("1200.5", {{"Rent", "650.5"}, {"Phone", "45"}})));
    MonthPlanForm form = app.controller.monthPlanForm();
    CHECK(form.monthlyMoney == "1200.50");
    REQUIRE(form.bills.size() == 2);
    CHECK(form.bills.at(0).name == "Rent");
    CHECK(form.bills.at(0).amount == "650.50");
    CHECK(form.bills.at(1).amount == "45.00");

    app.open();
    form = app.controller.monthPlanForm();
    CHECK(form.monthlyMoney == "1200.50");
    CHECK(form.bills.size() == 2);
}

TEST_CASE("monthly money: the first-run setup saves the same one amount, with the new error label") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("1200", {{"Rent", "800"}}));
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.controller.incomeForm().monthlyMoney == "1200.00");

    CHECK_FALSE(app.controller.saveIncomePlan("12.345", {}));
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Monthly money must be in whole cents.", true));
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
}

TEST_CASE("monthly money: skipping the setup says where to add it later") {
    App app;
    REQUIRE(app.controller.skipIncomeSetup());
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>(
              "Skipped. You can add your monthly money and bills from Budgets anytime.", false));
    CHECK_FALSE(app.controller.needsIncomeSetup());
    CHECK_FALSE(app.model.incomePlan()->monthlyMoneyCents.has_value());
}

TEST_CASE("monthly money: the model keeps zero and rejects a negative amount") {
    BudgetModel model;
    IncomePlan plan;
    plan.monthlyMoneyCents = 0;
    CHECK(model.setIncomePlan(plan));
    CHECK(model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(0));

    plan.monthlyMoneyCents = -1;
    QString error;
    CHECK_FALSE(model.setIncomePlan(plan, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(0));
}

TEST_CASE("monthly money: saving it through the controller shows left to budget on the screens") {
    App app;
    REQUIRE(app.controller.createBudget("Food", "300", monthStart(), monthEnd()));
    REQUIRE(app.controller.saveMonthPlan(entry("1000", {{"Rent", "650"}})));
    const BudgetScreen &screen = app.display.screens.back();
    CHECK(screen.monthlyMoney == "$1,000.00");
    CHECK(screen.leftToBudget == "$50.00");
    CHECK(screen.leftToBudgetLine == "$50.00 left to budget this month");
}

}  // TEST_SUITE
