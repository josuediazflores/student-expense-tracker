// The Budgets tab for one month: which budgets count, what was spent, status, pace, and the
// text of the month screen. Every case uses fixed dates; "today" is passed in.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetSummary.h"

#include <limits>

namespace {
const QDate kToday(2026, 12, 16);  // 16 days left in December, today and the 31st included
const QString kDash = QString::fromUtf8(" \xE2\x80\x93 ");  // " – " (en dash with spaces)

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

// A December budget of $700 with one $300 Food budget and the given spending, for screens.
struct December {
    BudgetModel model;
    BudgetController controller{model};

    December() { addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31)); }
    BudgetMonthScreen screen(const QDate &today = kToday, int year = 2026, int month = 12) {
        return controller.budgetMonthScreen(year, month, today);
    }
};
}  // namespace

TEST_SUITE("budget month summary") {

// ---- budgetStatus ----

TEST_CASE("status: over when spent is more than the budget, even at the end of the month") {
    CHECK(budgetStatus(DecimalCents(10001), 10000, 1.0) == BudgetStatus::Over);
    CHECK(budgetStatus(DecimalCents(10000), 10000, 1.0) != BudgetStatus::Over);
}

TEST_CASE("status: the watch line is exactly 85% of the budget") {
    CHECK(budgetStatus(DecimalCents(8499), 10000, 1.0) == BudgetStatus::OnTrack);
    CHECK(budgetStatus(DecimalCents(8500), 10000, 1.0) == BudgetStatus::Watch);
    CHECK(budgetStatus(DecimalCents(10000), 10000, 1.0) == BudgetStatus::Watch);
    // A fraction of a cent below the line is still below it.
    const auto justUnder = DecimalCents::fromDecimal("8499.9");
    REQUIRE(justUnder.has_value());
    CHECK(budgetStatus(*justUnder, 10000, 1.0) == BudgetStatus::OnTrack);
}

TEST_CASE("status: spending ahead of pace is a watch, spending on pace is not") {
    CHECK(budgetStatus(DecimalCents(5001), 10000, 0.5) == BudgetStatus::Watch);
    CHECK(budgetStatus(DecimalCents(5000), 10000, 0.5) == BudgetStatus::OnTrack);
    CHECK(budgetStatus(DecimalCents(2000), 10000, 0.5) == BudgetStatus::OnTrack);
}

TEST_CASE("status: a zero budget with nothing spent is on track, with spending it is over") {
    CHECK(budgetStatus(DecimalCents(0), 0, 0.5) == BudgetStatus::OnTrack);
    CHECK(budgetStatus(DecimalCents(0), 0, 1.0) == BudgetStatus::OnTrack);
    CHECK(budgetStatus(DecimalCents(1), 0, 1.0) == BudgetStatus::Over);
}

// ---- which budgets count ----

TEST_CASE("a budget inside the month counts, and is marked as exactly this month") {
    BudgetModel model;
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK(summary.firstDay == d(2026, 12, 1));
    CHECK(summary.lastDay == d(2026, 12, 31));
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).budgetIndex == 0);
    CHECK(summary.categories.at(0).wholeMonth);
    CHECK(summary.assignedCents == 30000);
}

TEST_CASE("a budget inside part of the month counts but is not the whole month") {
    BudgetModel model;
    addBudget(model, "Trip", 20000, d(2026, 12, 10), d(2026, 12, 20));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 1);
    CHECK_FALSE(summary.categories.at(0).wholeMonth);
}

TEST_CASE("a budget across months counts in full in each month it touches") {
    BudgetModel model;
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));
    const int years[] = {2026, 2026, 2027};
    const int months[] = {11, 12, 1};
    for (int i = 0; i < 3; ++i) {
        CAPTURE(months[i]);
        const BudgetMonthSummary summary = buildBudgetMonth(model, years[i], months[i], kToday);
        REQUIRE(summary.categories.size() == 1);
        CHECK(summary.categories.at(0).budgetIndex == 0);
        CHECK_FALSE(summary.categories.at(0).wholeMonth);
        CHECK(summary.assignedCents == 90000);
    }
    CHECK(buildBudgetMonth(model, 2027, 2, kToday).categories.isEmpty());
    CHECK(buildBudgetMonth(model, 2026, 10, kToday).categories.isEmpty());
}

TEST_CASE("a budget that only touches the month's first or last day still counts") {
    BudgetModel model;
    addBudget(model, "Before", 10000, d(2026, 11, 20), d(2026, 12, 1));
    addBudget(model, "After", 20000, d(2026, 12, 31), d(2027, 1, 10));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 2);
    CHECK(summary.assignedCents == 30000);
}

TEST_CASE("a budget outside the month does not count, and the rest keep their model index") {
    BudgetModel model;
    addBudget(model, "Old", 10000, d(2026, 10, 1), d(2026, 11, 30));
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Later", 20000, d(2027, 1, 1), d(2027, 1, 31));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).budgetIndex == 1);
    CHECK(summary.assignedCents == 30000);
}

TEST_CASE("counted budgets keep the order they were added in") {
    BudgetModel model;
    addBudget(model, "Zebra", 1000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Apple", 2000, d(2026, 12, 1), d(2026, 12, 31));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 2);
    CHECK(summary.categories.at(0).budgetIndex == 0);
    CHECK(summary.categories.at(1).budgetIndex == 1);
}

// ---- actual and spent ----

TEST_CASE("actual counts the budget's category inside its dates, not just inside the month") {
    BudgetModel model;
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));
    addExpense(model, "30", d(2026, 11, 20), "Meal plan");
    addExpense(model, "20", d(2026, 12, 5), "Meal plan");
    addExpense(model, "10", d(2027, 1, 5), "Meal plan");
    addExpense(model, "99", d(2027, 1, 20), "Meal plan");  // after the budget ended
    addExpense(model, "98", d(2026, 11, 10), "Meal plan");  // before it started

    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).actualCents == 6000);
    // Spent is only what was dated in December.
    CHECK(summary.spentCents == 2000);
}

TEST_CASE("actual matches the category without regard to case") {
    BudgetModel model;
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(model, "12.50", d(2026, 12, 3), "food");
    addExpense(model, "7.50", d(2026, 12, 4), "FOOD");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    CHECK(summary.categories.at(0).actualCents == 2000);
}

TEST_CASE("spent includes uncategorized expenses and categories without a budget") {
    BudgetModel model;
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(model, "10", d(2026, 12, 2), "Food");
    addExpense(model, "5", d(2026, 12, 3));                // uncategorized
    addExpense(model, "7", d(2026, 12, 4), "Fun");         // no budget for Fun
    addExpense(model, "100", d(2026, 11, 30), "Food");     // another month
    addExpense(model, "100", d(2027, 1, 1), "Food");       // another month
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK(summary.spentCents == 2200);
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).actualCents == 1000);
}

TEST_CASE("spent counts fractions of a cent exactly") {
    BudgetModel model;
    addExpense(model, "0.005", d(2026, 12, 2));
    addExpense(model, "0.005", d(2026, 12, 3));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    CHECK(summary.spentCents == 1);
}

// ---- the monthly budget ----

TEST_CASE("without a saved monthly budget it is the counted budgets added up") {
    BudgetModel model;
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fun", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(model, "100", d(2026, 12, 5), "Food");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK_FALSE(summary.hasMonthlyBudget);
    CHECK(summary.monthlyBudgetCents == 40000);
    CHECK(summary.notAssignedCents == 0);
    CHECK(summary.remainingCents == 30000);
}

TEST_CASE("with a saved monthly budget, not assigned is what the categories leave over") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(70000));
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fun", 20000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Old", 99999, d(2026, 10, 1), d(2026, 10, 31));  // not in December
    addExpense(model, "50", d(2026, 12, 5), "Food");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);

    CHECK(summary.hasMonthlyBudget);
    CHECK(summary.monthlyBudgetCents == 70000);
    CHECK(summary.assignedCents == 50000);
    CHECK(summary.notAssignedCents == 20000);
    CHECK(summary.remainingCents == 65000);
}

TEST_CASE("not assigned goes negative when the categories add up to more") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(40000));
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fun", 20000, d(2026, 12, 1), d(2026, 12, 31));
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).notAssignedCents == -10000);
}

TEST_CASE("remaining is the monthly budget minus everything spent, and can be negative") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(10000));
    addExpense(model, "125.25", d(2026, 12, 2));  // uncategorized spending counts
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    CHECK(summary.remainingCents == -2525);
    CHECK(summary.status == BudgetStatus::Over);
}

TEST_CASE("no budgets and no plan is an empty, on-track month") {
    BudgetModel model;
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    CHECK_FALSE(summary.hasMonthlyBudget);
    CHECK(summary.monthlyBudgetCents == 0);
    CHECK(summary.spentCents == 0);
    CHECK(summary.remainingCents == 0);
    CHECK(summary.notAssignedCents == 0);
    CHECK(summary.categories.isEmpty());
    CHECK(summary.status == BudgetStatus::OnTrack);
}

TEST_CASE("the month's status follows spent against the monthly budget and the month's pace") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(100000));
    addExpense(model, "100", d(2026, 12, 2));
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).status == BudgetStatus::OnTrack);

    addExpense(model, "800", d(2026, 12, 3));  // 90% used
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).status == BudgetStatus::Watch);

    addExpense(model, "101", d(2026, 12, 4));
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).status == BudgetStatus::Over);
}

// ---- timing and pace ----

TEST_CASE("a month is past, current or future against today's month") {
    BudgetModel model;
    CHECK(buildBudgetMonth(model, 2026, 11, kToday).timing == MonthTiming::Past);
    CHECK(buildBudgetMonth(model, 2025, 12, kToday).timing == MonthTiming::Past);
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).timing == MonthTiming::Current);
    CHECK(buildBudgetMonth(model, 2027, 1, kToday).timing == MonthTiming::Future);
    CHECK(buildBudgetMonth(model, 2026, 12, d(2026, 12, 1)).timing == MonthTiming::Current);
    CHECK(buildBudgetMonth(model, 2026, 12, d(2026, 12, 31)).timing == MonthTiming::Current);
}

TEST_CASE("the month's pace is the days through today over the days in the month") {
    BudgetModel model;
    CHECK(buildBudgetMonth(model, 2026, 12, kToday).paceFraction == doctest::Approx(16.0 / 31));
    CHECK(buildBudgetMonth(model, 2026, 12, d(2026, 12, 1)).paceFraction ==
          doctest::Approx(1.0 / 31));
    CHECK(buildBudgetMonth(model, 2026, 12, d(2026, 12, 31)).paceFraction == doctest::Approx(1.0));
    CHECK(buildBudgetMonth(model, 2026, 11, kToday).paceFraction == doctest::Approx(1.0));
    CHECK(buildBudgetMonth(model, 2027, 1, kToday).paceFraction == doctest::Approx(0.0));
    // A short month: Feb 2027 has 28 days.
    CHECK(buildBudgetMonth(model, 2027, 2, d(2027, 2, 14)).paceFraction ==
          doctest::Approx(14.0 / 28));
}

TEST_CASE("a category's pace is the days from its start through today over its length") {
    BudgetModel model;
    addBudget(model, "Trip", 20000, d(2026, 12, 11), d(2026, 12, 20));       // 10 days
    addBudget(model, "Meal plan", 90000, d(2026, 11, 15), d(2027, 1, 14));   // 61 days
    addBudget(model, "Later", 1000, d(2026, 12, 20), d(2026, 12, 29));
    addBudget(model, "Done", 1000, d(2026, 12, 1), d(2026, 12, 10));
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 4);
    CHECK(summary.categories.at(0).paceFraction == doctest::Approx(6.0 / 10));
    CHECK(summary.categories.at(1).paceFraction == doctest::Approx(32.0 / 61));
    CHECK(summary.categories.at(2).paceFraction == doctest::Approx(0.0));  // not started
    CHECK(summary.categories.at(3).paceFraction == doctest::Approx(1.0));  // over
}

TEST_CASE("a category's status uses its own spending and pace") {
    BudgetModel model;
    addBudget(model, "Fine", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fast", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Heavy", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Blown", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(model, "40", d(2026, 12, 2), "Fine");    // pace is 16/31, about 51.6%
    addExpense(model, "60", d(2026, 12, 2), "Fast");    // ahead of pace, below 85%
    addExpense(model, "90", d(2026, 12, 2), "Heavy");   // 85% or more
    addExpense(model, "100.01", d(2026, 12, 2), "Blown");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2026, 12, kToday);
    REQUIRE(summary.categories.size() == 4);
    CHECK(summary.categories.at(0).status == BudgetStatus::OnTrack);
    CHECK(summary.categories.at(1).status == BudgetStatus::Watch);
    CHECK(summary.categories.at(2).status == BudgetStatus::Watch);
    CHECK(summary.categories.at(3).status == BudgetStatus::Over);
}

TEST_CASE("a future month shows its budgets with nothing spent") {
    BudgetModel model;
    addBudget(model, "Food", 30000, d(2027, 1, 1), d(2027, 1, 31));
    addExpense(model, "20", d(2026, 12, 5), "Food");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2027, 1, kToday);
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).actualCents == 0);
    CHECK(summary.spentCents == 0);
    CHECK(summary.remainingCents == 30000);
    CHECK(summary.status == BudgetStatus::OnTrack);
}

// ---- the month screen ----

TEST_CASE("screen: the title and which month it is") {
    December dec;
    BudgetMonthScreen screen = dec.screen();
    CHECK(screen.year == 2026);
    CHECK(screen.month == 12);
    CHECK(screen.title == "December 2026 Budget");
    CHECK(screen.isCurrent);
    CHECK_FALSE(screen.isPast);
    CHECK_FALSE(screen.isFuture);

    screen = dec.screen(kToday, 2026, 11);
    CHECK(screen.title == "November 2026 Budget");
    CHECK(screen.isPast);
    CHECK_FALSE(screen.isCurrent);
    CHECK_FALSE(screen.isFuture);

    screen = dec.screen(kToday, 2027, 1);
    CHECK(screen.title == "January 2027 Budget");
    CHECK(screen.isFuture);
    CHECK_FALSE(screen.isCurrent);
    CHECK_FALSE(screen.isPast);
}

TEST_CASE("screen: the summary card with a saved monthly budget") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(70000));
    addExpense(dec.model, "32.50", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();

    CHECK(screen.hasMonthlyBudget);
    CHECK(screen.monthlyBudget == "$700.00");
    CHECK(screen.spent == "$32.50");
    CHECK(screen.remaining == "$667.50");
    CHECK(screen.leftToSpend == "$667.50");
    CHECK(screen.leftToSpendLabel == "Left to spend");
    CHECK(screen.leftOf == "of $700.00");
    CHECK(screen.spentFraction == doctest::Approx(32.5 / 700));
    CHECK_FALSE(screen.overBudget);
    CHECK(screen.status == BudgetStatus::OnTrack);
}

TEST_CASE("screen: large amounts get thousands separators") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(123450));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.monthlyBudget == "$1,234.50");
    CHECK(screen.leftOf == "of $1,234.50");
}

TEST_CASE("screen: the per-day line spreads what is left over today through the last day") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(70000));
    addExpense(dec.model, "32.50", d(2026, 12, 5), "Food");
    // $667.50 over 16 days is $41.71875, rounded down to the cent.
    CHECK(dec.screen().paceLine == "That's $41.71/day for the next 16 days.");

    December other;
    REQUIRE(other.model.setMonthlyBudgetCents(70000));
    addExpense(other.model, "35.50", d(2026, 12, 5), "Food");
    // $664.50 over 16 days is $41.53125.
    CHECK(other.screen().paceLine == "That's $41.53/day for the next 16 days.");
}

TEST_CASE("screen: on the last day the line says for today") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(70000));
    addExpense(dec.model, "695", d(2026, 12, 5), "Food");
    CHECK(dec.screen(d(2026, 12, 31)).paceLine == "That's $5.00/day for today.");
}

TEST_CASE("screen: over budget shows the overage, the Over label and no per-day line") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(70000));
    addExpense(dec.model, "720", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();

    CHECK(screen.remaining == "-$20.00");
    CHECK(screen.leftToSpend == "$20.00");
    CHECK(screen.leftToSpendLabel == "Over budget");
    CHECK(screen.overBudget);
    CHECK(screen.status == BudgetStatus::Over);
    CHECK(screen.spentFraction == doctest::Approx(1.0));
    CHECK(screen.paceLine == "You're over for this month.");
}

TEST_CASE("screen: a past month says Final and a future month says when it starts") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(70000));
    CHECK(dec.screen(kToday, 2026, 11).paceLine == "Final");
    CHECK(dec.screen(kToday, 2027, 1).paceLine == "Starts Jan 1");
    CHECK(dec.screen(kToday, 2027, 3).paceLine == "Starts Mar 1");
}

TEST_CASE("screen: a future month has nothing spent") {
    December dec;
    addBudget(dec.model, "Rent", 50000, d(2027, 1, 1), d(2027, 1, 31));
    addExpense(dec.model, "20", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen(kToday, 2027, 1);
    CHECK(screen.spent == "$0.00");
    CHECK(screen.remaining == "$500.00");
    CHECK(screen.leftToSpend == "$500.00");
    CHECK(screen.spentFraction == doctest::Approx(0.0));
}

TEST_CASE("screen: no budgets and no plan is $0.00 of $0.00, on track, and nothing planned") {
    BudgetModel model;
    BudgetController controller(model);
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);

    CHECK_FALSE(screen.hasMonthlyBudget);
    CHECK(screen.monthlyBudget == "$0.00");
    CHECK(screen.spent == "$0.00");
    CHECK(screen.remaining == "$0.00");
    CHECK(screen.leftToSpend == "$0.00");
    CHECK(screen.leftToSpendLabel == "Left to spend");
    CHECK(screen.leftOf == "of $0.00");
    CHECK(screen.spentFraction == doctest::Approx(0.0));  // never a division by zero
    CHECK_FALSE(screen.overBudget);
    CHECK(screen.status == BudgetStatus::OnTrack);
    CHECK_FALSE(screen.hasPlan);
    CHECK(screen.categories.isEmpty());
    CHECK(screen.notAssigned.isEmpty());
    CHECK_FALSE(screen.overAssigned);
}

TEST_CASE("screen: spending with no monthly budget and no budgets is over, with an empty ring") {
    BudgetModel model;
    BudgetController controller(model);
    addExpense(model, "5", d(2026, 12, 3));
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    CHECK(screen.spent == "$5.00");
    CHECK(screen.remaining == "-$5.00");
    CHECK(screen.status == BudgetStatus::Over);
    CHECK(screen.spentFraction == doctest::Approx(0.0));  // 0 when the monthly budget is 0
}

TEST_CASE("screen: without a saved monthly budget the categories added up stand in for it") {
    December dec;
    addBudget(dec.model, "Fun", 40000, d(2026, 12, 1), d(2026, 12, 31));
    addExpense(dec.model, "100", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();
    CHECK_FALSE(screen.hasMonthlyBudget);
    CHECK(screen.monthlyBudget == "$700.00");
    CHECK(screen.remaining == "$600.00");
    CHECK(screen.notAssigned.isEmpty());
    CHECK_FALSE(screen.overAssigned);
}

// ---- the monthly plan card ----

TEST_CASE("plan card: nothing saved means no plan") {
    December dec;
    const BudgetMonthScreen screen = dec.screen();
    CHECK_FALSE(screen.hasPlan);
    CHECK(screen.income.isEmpty());
    CHECK(screen.fixedBills.isEmpty());
    CHECK(screen.leftForSavings.isEmpty());
}

TEST_CASE("plan card: an allowance shows the budget and no income or savings") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(40000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.hasPlan);
    CHECK(screen.source == MoneySource::Allowance);
    CHECK(screen.income.isEmpty());
    CHECK(screen.fixedBills.isEmpty());
    CHECK(screen.leftForSavings.isEmpty());
    CHECK_FALSE(screen.savingsNegative);
}

TEST_CASE("plan card: an allowance with bills shows the bills and still no savings") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(40000));
    REQUIRE(dec.model.setIncomePlan({std::nullopt, {{"Phone", 4000}, {"Gym", 1050}}}));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.source == MoneySource::Allowance);
    CHECK(screen.fixedBills == "$50.50");
    CHECK(screen.leftForSavings.isEmpty());
}

TEST_CASE("plan card: an income minus bills minus the monthly budget is left for savings") {
    December dec;
    REQUIRE(dec.model.setIncomePlan({120000, {{"Rent", 65000}}}));
    REQUIRE(dec.model.setMonthlyBudgetCents(35000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.hasPlan);
    CHECK(screen.source == MoneySource::Income);
    CHECK(screen.income == "$1,200.00");
    CHECK(screen.fixedBills == "$650.00");
    CHECK(screen.leftForSavings == "$200.00");
    CHECK_FALSE(screen.savingsNegative);
}

TEST_CASE("plan card: a monthly budget bigger than income minus bills is negative savings") {
    December dec;
    REQUIRE(dec.model.setIncomePlan({120000, {{"Rent", 65000}}}));
    REQUIRE(dec.model.setMonthlyBudgetCents(60000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.leftForSavings == "-$50.00");
    CHECK(screen.savingsNegative);
}

TEST_CASE("plan card: an income with no bills leaves the bills out") {
    December dec;
    REQUIRE(dec.model.setIncomePlan({120000, {}}));
    REQUIRE(dec.model.setMonthlyBudgetCents(35000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.fixedBills.isEmpty());
    CHECK(screen.leftForSavings == "$850.00");
}

TEST_CASE("plan card: savings need both an income and a saved monthly budget") {
    December incomeOnly;
    REQUIRE(incomeOnly.model.setIncomePlan({120000, {{"Rent", 65000}}}));
    BudgetMonthScreen screen = incomeOnly.screen();
    CHECK(screen.hasPlan);
    CHECK(screen.source == MoneySource::Income);
    CHECK(screen.leftForSavings.isEmpty());

    // A skipped setup (no income, no bills) and no monthly budget is still no plan.
    December skipped;
    REQUIRE(skipped.model.setIncomePlan({std::nullopt, {}}));
    CHECK_FALSE(skipped.screen().hasPlan);
}

// ---- the category rows ----

TEST_CASE("row: a budget under its limit shows what is left") {
    December dec;
    addExpense(dec.model, "120", d(2026, 12, 5), "Food");
    const BudgetMonthScreen screen = dec.screen();
    REQUIRE(screen.categories.size() == 1);
    const BudgetMonthRow &row = screen.categories.at(0);
    CHECK(row.shownRow == 0);
    CHECK(row.category == "Food");
    CHECK(row.budgeted == "$300.00");
    CHECK(row.actual == "$120.00");
    CHECK(row.remaining == "$180.00 left");
    CHECK(row.covers.isEmpty());
    CHECK(row.spentFraction == doctest::Approx(0.4));
    CHECK(row.status == BudgetStatus::OnTrack);
}

TEST_CASE("row: a budget past its limit shows the overage and a full bar") {
    December dec;
    addExpense(dec.model, "320", d(2026, 12, 5), "Food");
    const BudgetMonthRow row = dec.screen().categories.at(0);
    CHECK(row.actual == "$320.00");
    CHECK(row.remaining == "$20.00 over");
    CHECK(row.spentFraction == doctest::Approx(1.0));
    CHECK(row.status == BudgetStatus::Over);
}

TEST_CASE("row: the shown row is the budget's model index, even when others are skipped") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Old", 10000, d(2026, 10, 1), d(2026, 10, 31));
    addBudget(model, "Food", 30000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Fun", 20000, d(2026, 12, 1), d(2026, 12, 31));
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    REQUIRE(screen.categories.size() == 2);
    CHECK(screen.categories.at(0).shownRow == 1);
    CHECK(screen.categories.at(0).category == "Food");
    CHECK(screen.categories.at(1).shownRow == 2);
    CHECK(screen.categories.at(1).category == "Fun");
}

TEST_CASE("row: a budget across months says what it covers, by dates, in every month it counts") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Meal plan", 90000, d(2026, 10, 15), d(2026, 12, 14));
    const QString expected = "Covers Oct 15" + kDash + "Dec 14";
    for (int month : {10, 11, 12}) {
        CAPTURE(month);
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, month, kToday);
        REQUIRE(screen.categories.size() == 1);
        CHECK(screen.categories.at(0).covers == expected);
    }
}

TEST_CASE("row: the covers line shows both years only when the years differ") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Meal plan", 90000, d(2026, 12, 15), d(2027, 1, 14));
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    REQUIRE(screen.categories.size() == 1);
    CHECK(screen.categories.at(0).covers == "Covers Dec 15, 2026" + kDash + "Jan 14, 2027");
}

TEST_CASE("row: a budget for part of one month still says what it covers") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Trip", 20000, d(2026, 12, 10), d(2026, 12, 20));
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    CHECK(screen.categories.at(0).covers == "Covers Dec 10" + kDash + "Dec 20");
}

TEST_CASE("row: the pace mark is only there while the budget is running today") {
    BudgetModel model;
    BudgetController controller(model);
    addBudget(model, "Trip", 20000, d(2026, 12, 11), d(2026, 12, 20));
    addBudget(model, "Done", 1000, d(2026, 12, 1), d(2026, 12, 10));
    addBudget(model, "Later", 1000, d(2026, 12, 21), d(2026, 12, 31));
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    REQUIRE(screen.categories.size() == 3);
    CHECK(screen.categories.at(0).paceFraction == doctest::Approx(6.0 / 10));
    CHECK(screen.categories.at(1).paceFraction == doctest::Approx(-1.0));
    CHECK(screen.categories.at(2).paceFraction == doctest::Approx(-1.0));

    // The same budgets seen from a later day: none is running, so no marks at all.
    const BudgetMonthScreen later = controller.budgetMonthScreen(2026, 12, d(2027, 2, 1));
    for (const BudgetMonthRow &row : later.categories) CHECK(row.paceFraction == doctest::Approx(-1.0));
}

TEST_CASE("row: a budget that is all of this month has the month's pace") {
    December dec;
    CHECK(dec.screen().categories.at(0).paceFraction == doctest::Approx(16.0 / 31));
}

TEST_CASE("row: spending that is not in a category stays out of every row but counts as spent") {
    December dec;
    addExpense(dec.model, "10", d(2026, 12, 2), "Food");
    addExpense(dec.model, "5", d(2026, 12, 3));
    addExpense(dec.model, "7", d(2026, 12, 4), "Fun");
    const BudgetMonthScreen screen = dec.screen();
    REQUIRE(screen.categories.size() == 1);
    CHECK(screen.categories.at(0).actual == "$10.00");
    CHECK(screen.spent == "$22.00");
}

// ---- not assigned yet ----

TEST_CASE("not assigned: the part of the monthly budget no category has") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(50000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.notAssigned == "$200.00");
    CHECK_FALSE(screen.overAssigned);
}

TEST_CASE("not assigned: categories above the monthly budget show the amount over") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(25000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.overAssigned);
    CHECK(screen.notAssigned == "$50.00");  // the amount, not a negative
}

TEST_CASE("not assigned: categories that exactly fill the monthly budget leave nothing") {
    December dec;
    REQUIRE(dec.model.setMonthlyBudgetCents(30000));
    const BudgetMonthScreen screen = dec.screen();
    CHECK(screen.notAssigned == "$0.00");
    CHECK_FALSE(screen.overAssigned);
}

// ---- review round 1: before a period starts, and amounts at the edge of qint64 ----

TEST_CASE("status: with pace 0 the pace rule does not apply, the 85% and over rules still do") {
    CHECK(budgetStatus(DecimalCents(1), 70000, 0.0) == BudgetStatus::OnTrack);
    CHECK(budgetStatus(DecimalCents(60000), 70000, 0.0) == BudgetStatus::Watch);
    CHECK(budgetStatus(DecimalCents(70001), 70000, 0.0) == BudgetStatus::Over);
}

TEST_CASE("a future month with spending dated inside it is on track, in the summary and the row") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(70000));
    addBudget(model, "Food", 30000, d(2027, 1, 1), d(2027, 1, 31));
    addExpense(model, "1", d(2027, 1, 5), "Food");
    const BudgetMonthSummary summary = buildBudgetMonth(model, 2027, 1, kToday);
    CHECK(summary.status == BudgetStatus::OnTrack);
    REQUIRE(summary.categories.size() == 1);
    CHECK(summary.categories.at(0).status == BudgetStatus::OnTrack);
}

TEST_CASE("screen: plan amounts that would leave qint64 never show a wrapped positive savings") {
    BudgetModel model;
    IncomePlan plan;
    plan.monthlyIncomeCents = 1;
    plan.bills = {{"Rent", std::numeric_limits<qint64>::max() - 5}, {"Gym", 5}};
    if (!model.setIncomePlan(plan)) {  // the model may refuse these amounts outright
        plan.monthlyIncomeCents = std::numeric_limits<qint64>::max();
        REQUIRE(model.setIncomePlan(plan));
    }
    REQUIRE(model.setMonthlyBudgetCents(std::numeric_limits<qint64>::max()));
    BudgetController controller{model};
    const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
    CHECK((screen.leftForSavings.isEmpty() || screen.savingsNegative));
}

}  // TEST_SUITE
