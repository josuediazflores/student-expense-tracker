// The Quarter budget period, from docs/plans/quarter-budget.md: which budget quarter holds a day,
// the bills prorated to a range, the week-by-week allowance (buildQuarterWeek), the model's
// BudgetPeriodPlan, and the controller's Budgets and Home screens in quarter mode.
// Every expected number below is worked out by hand from the plan's rules, never read back from
// the code. Dates for 2026-27: Sep 21, 2026 is a Monday; Fall 2026 is Sep 21 to Jan 3, 2027 (105
// days, 16 weeks: Mon Sep 21 to Sat Sep 26 is 6 days, then 14 full Sunday-Saturday weeks, then
// Sun Jan 3 alone); Winter 2027 is Jan 4 to Mar 29; Spring 2027 is Mar 30 to Jun 10.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetSummary.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <limits>
#include <optional>

namespace {
const qint64 kMax = std::numeric_limits<qint64>::max();

// " · " with the real middle dot (U+00B7); " − " with the real minus sign (U+2212).
const QString kDot = QString::fromUtf8(" \xC2\xB7 ");
const QString kMinus = QString::fromUtf8(" \xE2\x88\x92 ");

QDate d(int year, int month, int day) { return QDate(year, month, day); }

DecimalCents cents(const char *decimal) {
    const std::optional<DecimalCents> parsed = DecimalCents::fromDecimal(QString::fromLatin1(decimal));
    REQUIRE(parsed.has_value());
    return *parsed;
}

void setBills(BudgetModel &model, std::optional<qint64> money, QVector<FixedBill> bills = {}) {
    IncomePlan plan;
    plan.monthlyMoneyCents = money;
    plan.bills = bills;
    QString error;
    REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
}

void setPeriod(BudgetModel &model, BudgetPeriodKind kind, std::optional<qint64> money,
               const QDate &customStart = QDate(), const QDate &customEnd = QDate()) {
    BudgetPeriodPlan plan;
    plan.kind = kind;
    plan.quarterMoneyCents = money;
    plan.customStart = customStart;
    plan.customEnd = customEnd;
    QString error;
    REQUIRE_MESSAGE(model.setPeriodPlan(plan, &error), error.toStdString());
}

void quarterMode(BudgetModel &model, qint64 money) { setPeriod(model, BudgetPeriodKind::Quarter, money); }

void spend(BudgetModel &model, const QString &amount, const QDate &date) {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(amount, date, QString(), &error), error.toStdString());
}

// The week for `today`, which the test says must exist.
QuarterWeek weekFor(const BudgetModel &model, const QDate &today) {
    const std::optional<QuarterWeek> week = buildQuarterWeek(model, today);
    REQUIRE(week.has_value());
    return *week;
}

struct App {
    BudgetModel model;
    BudgetController controller{model};
};

const QString kFallTitle = QString::fromUtf8("Fall 2026 \xC2\xB7 Sep 21 to Jan 3");
const QString kMoneyHint =
    "Your financial aid refund, your allowance, or the most you want to spend this quarter. "
    "Bills come out of it, and the rest is spread over the quarter's weeks.";
const QString kDatesHint =
    "The app knows SCU's quarters from Sep 21, 2026 to Jun 10, 2027. Choose Set up to pick your "
    "own start and end dates.";
}  // namespace

TEST_SUITE("quarter period") {

// ---- which quarter ----

TEST_CASE("the calendar budget quarters run from one start to the day before the next") {
    const QVector<BudgetQuarter> quarters = calendarBudgetQuarters();
    REQUIRE(quarters.size() == 3);
    CHECK(quarters.at(0).name == "Fall 2026");
    CHECK(quarters.at(0).start == d(2026, 9, 21));
    CHECK(quarters.at(0).end == d(2027, 1, 3));
    CHECK(quarters.at(1).name == "Winter 2027");
    CHECK(quarters.at(1).start == d(2027, 1, 4));
    CHECK(quarters.at(1).end == d(2027, 3, 29));
    CHECK(quarters.at(2).name == "Spring 2027");
    CHECK(quarters.at(2).start == d(2027, 3, 30));
    CHECK(quarters.at(2).end == d(2027, 6, 10));  // the last one ends on its own last day of finals
    for (const BudgetQuarter &quarter : quarters) CHECK_FALSE(quarter.custom);
}

TEST_CASE("a class day belongs to its own budget quarter, on both edges of each quarter") {
    const BudgetPeriodPlan plan;
    const std::optional<BudgetQuarter> fall = budgetQuarterFor(plan, d(2026, 10, 15));
    REQUIRE(fall.has_value());
    CHECK(fall->name == "Fall 2026");
    CHECK_FALSE(fall->custom);

    CHECK(budgetQuarterFor(plan, d(2026, 9, 21))->name == "Fall 2026");
    CHECK(budgetQuarterFor(plan, d(2027, 1, 3))->name == "Fall 2026");
    CHECK(budgetQuarterFor(plan, d(2027, 1, 4))->name == "Winter 2027");
    CHECK(budgetQuarterFor(plan, d(2027, 3, 29))->name == "Winter 2027");
    CHECK(budgetQuarterFor(plan, d(2027, 3, 30))->name == "Spring 2027");
    CHECK(budgetQuarterFor(plan, d(2027, 6, 10))->name == "Spring 2027");
}

TEST_CASE("a break day belongs to the quarter before it, so the money lasts through the break") {
    const BudgetPeriodPlan plan;
    const std::optional<BudgetQuarter> winterBreak = budgetQuarterFor(plan, d(2026, 12, 20));
    REQUIRE(winterBreak.has_value());
    CHECK(winterBreak->name == "Fall 2026");
    CHECK(winterBreak->start == d(2026, 9, 21));
    CHECK(winterBreak->end == d(2027, 1, 3));
    // Winter's budget quarter runs through Mar 29, the day before Spring starts.
    CHECK(budgetQuarterFor(plan, d(2027, 3, 25))->name == "Winter 2027");
}

TEST_CASE("a day before Sep 21, 2026 has no quarter without custom dates") {
    CHECK_FALSE(budgetQuarterFor(BudgetPeriodPlan(), d(2026, 9, 20)).has_value());
    CHECK_FALSE(budgetQuarterFor(BudgetPeriodPlan(), d(2026, 8, 1)).has_value());
}

TEST_CASE("a day after Jun 10, 2027 has no quarter without custom dates") {
    CHECK_FALSE(budgetQuarterFor(BudgetPeriodPlan(), d(2027, 6, 11)).has_value());
    CHECK_FALSE(budgetQuarterFor(BudgetPeriodPlan(), d(2027, 7, 1)).has_value());
}

TEST_CASE("custom dates that hold the day are named Your dates and marked custom") {
    BudgetPeriodPlan plan;
    plan.kind = BudgetPeriodKind::Quarter;
    plan.customStart = d(2027, 6, 11);
    plan.customEnd = d(2027, 9, 20);

    const std::optional<BudgetQuarter> custom = budgetQuarterFor(plan, d(2027, 7, 1));
    REQUIRE(custom.has_value());
    CHECK(custom->name == "Your dates");
    CHECK(custom->custom);
    CHECK(custom->start == d(2027, 6, 11));
    CHECK(custom->end == d(2027, 9, 20));

    CHECK(budgetQuarterFor(plan, d(2027, 6, 11))->custom);   // the first day
    CHECK(budgetQuarterFor(plan, d(2027, 9, 20))->custom);   // the last day
    CHECK_FALSE(budgetQuarterFor(plan, d(2027, 9, 21)).has_value());  // past the custom dates
    CHECK_FALSE(budgetQuarterFor(plan, d(2027, 6, 10))->custom);      // Spring still wins on its days
}

TEST_CASE("a calendar quarter wins over custom dates that also hold the day") {
    BudgetPeriodPlan plan;
    plan.customStart = d(2026, 9, 1);
    plan.customEnd = d(2026, 12, 31);
    const std::optional<BudgetQuarter> quarter = budgetQuarterFor(plan, d(2026, 10, 1));
    REQUIRE(quarter.has_value());
    CHECK(quarter->name == "Fall 2026");
    CHECK_FALSE(quarter->custom);
}

// ---- bills prorated to a range ----

TEST_CASE("bills are prorated by day for each calendar month the range touches") {
    // 930.00 a month over Sep 21, 2026 to Jan 3, 2027:
    // Sep 10/30 days = 310.00, Oct, Nov, Dec in full = 930.00 each, Jan 3/31 days = 90.00.
    CHECK(proratedBillsCents(93000, d(2026, 9, 21), d(2027, 1, 3)) == 319000);
    // A whole month is the monthly amount.
    CHECK(proratedBillsCents(93000, d(2026, 10, 1), d(2026, 10, 31)) == 93000);
    CHECK(proratedBillsCents(0, d(2026, 9, 21), d(2027, 1, 3)) == 0);
}

TEST_CASE("bills inside one month are the monthly amount times the days over the month's days") {
    // 600.00 a month, Dec 1 to Dec 10: 60000 * 10 / 31 = 19354.83, rounded to 19355.
    CHECK(proratedBillsCents(60000, d(2026, 12, 1), d(2026, 12, 10)) == 19355);
    // One day of a 30-day month: 90000 / 30 = 3000 exactly.
    CHECK(proratedBillsCents(90000, d(2026, 9, 5), d(2026, 9, 5)) == 3000);
}

TEST_CASE("each month's share is rounded half up before the shares are added") {
    // 1 cent a month over 15 of 30 days is 0.5, which rounds up to 1.
    CHECK(proratedBillsCents(1, d(2026, 9, 1), d(2026, 9, 15)) == 1);
    // 3 cents over 15 of 30 days is 1.5, which rounds up to 2.
    CHECK(proratedBillsCents(3, d(2026, 9, 1), d(2026, 9, 15)) == 2);
    // 1 cent over 14 of 30 days is 0.47, which rounds down to 0.
    CHECK(proratedBillsCents(1, d(2026, 9, 1), d(2026, 9, 14)) == 0);
    // Two months, each share rounded on its own: 1 cent over Sep 16 to 30 (15 of 30 = 0.5 -> 1)
    // plus Oct 1 to 15 (15 of 31 = 0.48 -> 0).
    CHECK(proratedBillsCents(1, d(2026, 9, 16), d(2026, 10, 15)) == 1);
}

// ---- the week figures ----

TEST_CASE("the worked example: $3,000.00 on the first Monday of Fall 2026") {
    BudgetModel model;
    quarterMode(model, 300000);
    const QuarterWeek week = weekFor(model, d(2026, 9, 21));

    CHECK(week.quarter.name == "Fall 2026");
    CHECK(week.moneyCents == 300000);
    CHECK(week.billsCents == 0);
    CHECK(week.weekNumber == 1);
    CHECK(week.weekCount == 16);
    CHECK(week.weekStart == d(2026, 9, 21));  // the quarter's first day, not the Sunday before
    CHECK(week.weekEnd == d(2026, 9, 26));
    CHECK(week.weekAllowanceCents == 17142);  // floor(300000 * 6 / 105)
    CHECK(week.leftThisWeekCents == 17142);
    CHECK(week.leftTodayCents == 2857);       // floor(17142 / 6)
    CHECK(week.spentCents == 0);
    CHECK(week.leftCents == 300000);
}

TEST_CASE("a quarter week is empty for Monthly, without quarter money, and without a quarter") {
    BudgetModel monthly;
    setPeriod(monthly, BudgetPeriodKind::Monthly, 300000);
    CHECK_FALSE(buildQuarterWeek(monthly, d(2026, 9, 21)).has_value());

    BudgetModel noMoney;
    setPeriod(noMoney, BudgetPeriodKind::Quarter, std::nullopt);
    CHECK_FALSE(buildQuarterWeek(noMoney, d(2026, 9, 21)).has_value());

    BudgetModel fresh;
    CHECK_FALSE(buildQuarterWeek(fresh, d(2026, 9, 21)).has_value());

    BudgetModel noQuarter;
    quarterMode(noQuarter, 300000);
    CHECK_FALSE(buildQuarterWeek(noQuarter, d(2027, 7, 1)).has_value());   // after Spring
    CHECK_FALSE(buildQuarterWeek(noQuarter, d(2026, 9, 20)).has_value());  // before Fall
}

TEST_CASE("quarter money of $0 still makes a week, with nothing to spend") {
    BudgetModel model;
    quarterMode(model, 0);
    const QuarterWeek week = weekFor(model, d(2026, 9, 21));
    CHECK(week.weekAllowanceCents == 0);
    CHECK(week.leftCents == 0);
}

TEST_CASE("custom dates give weeks past the known quarters, clipped to the dates") {
    // Jun 11, 2027 is a Friday and Sep 20 a Monday: 102 days. Weeks: Jun 11-12 (2 days), 14 full
    // weeks, Sep 19-20 (2 days) = 16. Jul 1 is in the 4th week, Sun Jun 27 to Sat Jul 3; from
    // Jun 27 through Sep 20 is 102 - 2 - 7 - 7 = 86 days.
    BudgetModel model;
    setPeriod(model, BudgetPeriodKind::Quarter, 102000, d(2027, 6, 11), d(2027, 9, 20));
    const QuarterWeek week = weekFor(model, d(2027, 7, 1));

    CHECK(week.quarter.name == "Your dates");
    CHECK(week.quarter.custom);
    CHECK(week.weekNumber == 4);
    CHECK(week.weekCount == 16);
    CHECK(week.weekStart == d(2027, 6, 27));
    CHECK(week.weekEnd == d(2027, 7, 3));
    CHECK(week.weekAllowanceCents == 8302);  // floor(102000 * 7 / 86) = floor(8302.3)
}

TEST_CASE("an underspent week raises the next week's allowance by exactly the rule") {
    // Week 2 is Sun Sep 27 to Sat Oct 3 (7 days); from Sep 27 through Jan 3 is 105 - 6 = 99 days.
    // Nothing spent in week 1: floor(300000 * 7 / 99) = floor(21212.12) = 21212.
    BudgetModel none;
    quarterMode(none, 300000);
    const QuarterWeek unspent = weekFor(none, d(2026, 9, 27));
    CHECK(unspent.weekNumber == 2);
    CHECK(unspent.weekStart == d(2026, 9, 27));
    CHECK(unspent.weekEnd == d(2026, 10, 3));
    CHECK(unspent.weekAllowanceCents == 21212);

    // Week 1's own allowance was 17142; spending exactly that leaves 282858 for week 2:
    // floor(282858 * 7 / 99) = floor(20000.06) = 20000. So not spending 17142 lifts week 2 by 1212.
    BudgetModel exact;
    quarterMode(exact, 300000);
    spend(exact, "171.42", d(2026, 9, 22));
    CHECK(weekFor(exact, d(2026, 9, 27)).weekAllowanceCents == 20000);
}

TEST_CASE("an overspent week shrinks the later weeks") {
    // $400.00 spent in week 1 leaves 260000: floor(260000 * 7 / 99) = floor(18383.83) = 18383.
    BudgetModel model;
    quarterMode(model, 300000);
    spend(model, "400", d(2026, 9, 22));
    const QuarterWeek week = weekFor(model, d(2026, 9, 27));
    CHECK(week.weekAllowanceCents == 18383);
    CHECK(week.spentCents == 40000);
    CHECK(week.leftCents == 260000);
}

TEST_CASE("a used-up quarter has a zero allowance and the week's spending is what is left, negative") {
    // $100.00 of money, all of it spent in week 1. In week 2 the remaining money is 0, so the
    // allowance is 0; $5.00 spent today makes the week -500, and so is today.
    BudgetModel model;
    quarterMode(model, 10000);
    spend(model, "100", d(2026, 9, 22));
    spend(model, "5", d(2026, 9, 28));
    const QuarterWeek week = weekFor(model, d(2026, 9, 28));

    CHECK(week.weekAllowanceCents == 0);
    CHECK(week.leftThisWeekCents == -500);
    CHECK(week.leftTodayCents == -500);
    CHECK(week.leftCents == -500);  // 10000 - 10500

    // Overspent in an earlier week: remaining is negative, the allowance is still 0, not negative.
    BudgetModel over;
    quarterMode(over, 10000);
    spend(over, "150", d(2026, 9, 22));
    const QuarterWeek later = weekFor(over, d(2026, 9, 28));
    CHECK(later.weekAllowanceCents == 0);
    CHECK(later.leftThisWeekCents == 0);
    CHECK(later.leftTodayCents == 0);
    CHECK(later.leftCents == -5000);
}

TEST_CASE("left today shares what is left of the week over the days from today, minus today's spending") {
    // Week 2 (Sep 27 to Oct 3), allowance 21212. Spent $30.00 on Sun Sep 27, $10.00 on Mon Sep 28,
    // $5.00 today, Tue Sep 29. T = 21212 - 4000 = 17212 over the 5 days Tue to Sat:
    // floor(17212 / 5) = 3442, minus the 500 spent today = 2942. The week has 21212 - 4500 left.
    BudgetModel model;
    quarterMode(model, 300000);
    spend(model, "30", d(2026, 9, 27));
    spend(model, "10", d(2026, 9, 28));
    spend(model, "5", d(2026, 9, 29));
    const QuarterWeek week = weekFor(model, d(2026, 9, 29));

    CHECK(week.weekAllowanceCents == 21212);
    CHECK(week.leftThisWeekCents == 16712);
    CHECK(week.leftTodayCents == 2942);
}

TEST_CASE("a one-day last week (Sun Jan 3, 2027) gets all the money that is left") {
    // $2,800.00 spent on Dec 1 leaves 20000 at the start of week 16, which is one day long:
    // allowance = 20000 * 1 / 1. $25.00 spent on Jan 3 leaves 17500 for the week and for today.
    BudgetModel model;
    quarterMode(model, 300000);
    spend(model, "2800", d(2026, 12, 1));
    spend(model, "25", d(2027, 1, 3));
    const QuarterWeek week = weekFor(model, d(2027, 1, 3));

    CHECK(week.weekNumber == 16);
    CHECK(week.weekCount == 16);
    CHECK(week.weekStart == d(2027, 1, 3));
    CHECK(week.weekEnd == d(2027, 1, 3));
    CHECK(week.weekAllowanceCents == 20000);
    CHECK(week.leftThisWeekCents == 17500);
    CHECK(week.leftTodayCents == 17500);
}

TEST_CASE("fractional-cent expenses floor the allowance but keep the left amounts exact") {
    // $12.345 = 1234.5 cents spent on Mon Sep 21.
    // Week 1, today Sep 21: allowance 17142; left this week 17142 - 1234.5 = 15907.5;
    // left today floor(17142 / 6) = 2857 minus 1234.5 spent today = 1622.5.
    BudgetModel model;
    quarterMode(model, 300000);
    spend(model, "12.345", d(2026, 9, 21));
    const QuarterWeek first = weekFor(model, d(2026, 9, 21));
    CHECK(first.weekAllowanceCents == 17142);
    CHECK(first.leftThisWeekCents == cents("15907.5"));
    CHECK(first.leftTodayCents == cents("1622.5"));
    CHECK(first.leftCents == cents("298765.5"));

    // Week 2: remaining 298765.5 floors to W = 298765; floor(298765 * 7 / 99) = 21124.
    const QuarterWeek second = weekFor(model, d(2026, 9, 28));
    CHECK(second.weekAllowanceCents == 21124);
}

TEST_CASE("bills prorated to the quarter come out of the money") {
    // $5,000.00 of quarter money, $930.00 a month in bills: 319000 over Fall.
    // Remaining 500000 - 319000 = 181000; week 1 allowance floor(181000 * 6 / 105) = 10342;
    // left today floor(10342 / 6) = 1723.
    BudgetModel model;
    setBills(model, std::nullopt, {{"Rent", 93000}});
    quarterMode(model, 500000);
    const QuarterWeek week = weekFor(model, d(2026, 9, 21));

    CHECK(week.billsCents == 319000);
    CHECK(week.leftCents == 181000);
    CHECK(week.weekAllowanceCents == 10342);
    CHECK(week.leftTodayCents == 1723);
}

TEST_CASE("bills larger than the quarter money leave nothing to spend and a negative left") {
    BudgetModel model;
    setBills(model, std::nullopt, {{"Rent", 93000}});
    quarterMode(model, 300000);
    const QuarterWeek week = weekFor(model, d(2026, 9, 21));
    CHECK(week.leftCents == -19000);  // 300000 - 319000
    CHECK(week.weekAllowanceCents == 0);
}

TEST_CASE("expenses outside the quarter do not count") {
    BudgetModel model;
    quarterMode(model, 300000);
    spend(model, "500", d(2026, 9, 20));  // the day before Fall starts
    spend(model, "500", d(2027, 1, 4));   // the day after Fall ends
    const QuarterWeek week = weekFor(model, d(2026, 9, 28));

    CHECK(week.spentCents == 0);
    CHECK(week.leftCents == 300000);
    CHECK(week.weekAllowanceCents == 21212);  // the same as with nothing spent
}

TEST_CASE("every expense counts as spent, categorized or not") {
    BudgetModel model;
    quarterMode(model, 300000);
    QString error;
    REQUIRE(model.addExpense("10", d(2026, 10, 1), "Food", &error));
    REQUIRE(model.addExpense("20", d(2026, 10, 2), QString(), &error));
    const QuarterWeek week = weekFor(model, d(2026, 10, 5));
    CHECK(week.spentCents == 3000);
    CHECK(week.leftCents == 297000);
}

TEST_CASE("the largest possible quarter money does not overflow") {
    // floor(kMax * 6 / 105) and floor(kMax * 7 / 99), worked out in exact integer arithmetic.
    BudgetModel model;
    quarterMode(model, kMax);
    const QuarterWeek first = weekFor(model, d(2026, 9, 21));
    CHECK(first.weekAllowanceCents == 527049830677415760);
    CHECK(first.leftCents == DecimalCents(kMax));

    const QuarterWeek second = weekFor(model, d(2026, 9, 27));
    CHECK(second.weekAllowanceCents == 652157618767509400);

    BudgetModel big;
    quarterMode(big, 9000000000000000);  // 9e15 cents
    CHECK(weekFor(big, d(2026, 9, 21)).weekAllowanceCents == 514285714285714);  // floor(9e15 * 6 / 105)
}

// ---- BudgetModel::setPeriodPlan ----

TEST_CASE("a new model budgets by month with no quarter money and no custom dates") {
    const BudgetModel model;
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Monthly);
    CHECK_FALSE(model.periodPlan().quarterMoneyCents.has_value());
    CHECK_FALSE(model.periodPlan().customStart.isValid());
    CHECK_FALSE(model.periodPlan().customEnd.isValid());
}

TEST_CASE("setPeriodPlan accepts a quarter plan with money, with custom dates, and zero money") {
    BudgetModel model;
    BudgetPeriodPlan plan;
    plan.kind = BudgetPeriodKind::Quarter;
    plan.quarterMoneyCents = 300000;
    QString error;
    CHECK(model.setPeriodPlan(plan, &error));
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Quarter);
    CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));

    plan.quarterMoneyCents = 0;
    plan.customStart = d(2027, 6, 11);
    plan.customEnd = d(2027, 9, 20);
    CHECK(model.setPeriodPlan(plan, &error));
    CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(0));
    CHECK(model.periodPlan().customStart == d(2027, 6, 11));
    CHECK(model.periodPlan().customEnd == d(2027, 9, 20));

    // One day is a span; 366 days start to end inclusive is the longest.
    plan.customStart = d(2027, 6, 11);
    plan.customEnd = d(2027, 6, 11);
    CHECK(model.setPeriodPlan(plan, &error));
    plan.customEnd = d(2028, 6, 10);  // 366 days inclusive
    CHECK(model.setPeriodPlan(plan, &error));
}

TEST_CASE("setPeriodPlan rejects bad plans with a message and leaves the plan alone") {
    BudgetModel model;
    quarterMode(model, 300000);

    struct Bad {
        const char *why;
        BudgetPeriodPlan plan;
    };
    BudgetPeriodPlan negative;
    negative.quarterMoneyCents = -1;
    BudgetPeriodPlan onlyStart;
    onlyStart.customStart = d(2027, 6, 11);
    BudgetPeriodPlan onlyEnd;
    onlyEnd.customEnd = d(2027, 9, 20);
    BudgetPeriodPlan backwards;
    backwards.customStart = d(2027, 9, 20);
    backwards.customEnd = d(2027, 6, 11);
    BudgetPeriodPlan tooLong;
    tooLong.customStart = d(2027, 6, 11);
    tooLong.customEnd = d(2028, 6, 11);  // 367 days inclusive
    BudgetPeriodPlan invalidDate;
    invalidDate.customStart = d(2027, 2, 30);
    invalidDate.customEnd = d(2027, 9, 20);

    for (const Bad &bad : {Bad{"negative money", negative}, Bad{"only a start date", onlyStart},
                           Bad{"only an end date", onlyEnd}, Bad{"end before start", backwards},
                           Bad{"over 366 days", tooLong}, Bad{"an invalid date", invalidDate}}) {
        CAPTURE(bad.why);
        QString error;
        CHECK_FALSE(model.setPeriodPlan(bad.plan, &error));
        CHECK_FALSE(error.isEmpty());
        CHECK(model.periodPlan().kind == BudgetPeriodKind::Quarter);
        CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
        CHECK_FALSE(model.periodPlan().customStart.isValid());
    }
}

// ---- the controller: the period choice ----

TEST_CASE("setBudgetPeriod saves the kind and budgetPeriod reads it") {
    App app;
    CHECK(app.controller.budgetPeriod() == BudgetPeriodKind::Monthly);
    REQUIRE(app.controller.setBudgetPeriod(BudgetPeriodKind::Quarter));
    CHECK(app.controller.budgetPeriod() == BudgetPeriodKind::Quarter);
    CHECK(app.model.periodPlan().kind == BudgetPeriodKind::Quarter);

    // The quarter money stays as saved when the kind changes.
    quarterMode(app.model, 300000);
    REQUIRE(app.controller.setBudgetPeriod(BudgetPeriodKind::Monthly));
    CHECK(app.controller.budgetPeriod() == BudgetPeriodKind::Monthly);
    CHECK(app.model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
}

// ---- the controller: the Budgets money card ----

TEST_CASE("quarter mode fills the money card as of today and leaves left to budget empty") {
    App app;
    setBills(app.model, 120000, {{"Rent", 93000}});
    quarterMode(app.model, 500000);
    // Bills: 930.00 prorated to Fall is 3,190.00. Left for the quarter 5000.00 - 3190.00 = 1810.00.
    // Week 1 allowance 10342 -> $103.42.
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2026, 9, d(2026, 9, 21));

    CHECK(screen.quarterMode);
    CHECK(screen.quarterTitle == kFallTitle);
    CHECK(screen.quarterMoney == "$5,000.00");
    CHECK(screen.quarterBills == "$3,190.00");
    CHECK(screen.quarterLeft == "$1,810.00");
    CHECK_FALSE(screen.quarterLeftNegative);
    CHECK(screen.weekLeft == "$103.42");
    CHECK(screen.weekLeftLabel == "Left to spend this week" + kDot + "Week 1 of 16");
    CHECK_FALSE(screen.weekLeftNegative);
    CHECK(screen.quarterPrompt.isEmpty());
    CHECK(screen.quarterPromptHint.isEmpty());
    CHECK(screen.leftToBudget.isEmpty());
    CHECK(screen.leftToBudgetLine.isEmpty());
    CHECK_FALSE(screen.leftToBudgetNegative);
}

TEST_CASE("the quarter fields describe today's quarter on every month shown") {
    App app;
    quarterMode(app.model, 300000);
    const BudgetMonthScreen december = app.controller.budgetMonthScreen(2026, 12, d(2026, 9, 21));
    CHECK(december.quarterMode);
    CHECK(december.quarterTitle == kFallTitle);
    CHECK(december.weekLeft == "$171.42");
    CHECK(december.weekLeftLabel == "Left to spend this week" + kDot + "Week 1 of 16");
    CHECK(december.quarterBills.isEmpty());  // no bills
    CHECK(december.quarterLeft == "$3,000.00");
}

TEST_CASE("a negative quarter and week show a minus sign and are marked negative") {
    App app;
    quarterMode(app.model, 10000);
    spend(app.model, "100", d(2026, 9, 22));
    spend(app.model, "5", d(2026, 9, 28));
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2026, 9, d(2026, 9, 28));
    CHECK(screen.quarterLeft == "-$5.00");
    CHECK(screen.quarterLeftNegative);
    CHECK(screen.weekLeft == "-$5.00");
    CHECK(screen.weekLeftNegative);
}

TEST_CASE("quarter mode without quarter money asks for it, and has no figures") {
    App app;
    setPeriod(app.model, BudgetPeriodKind::Quarter, std::nullopt);
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2026, 9, d(2026, 9, 21));

    CHECK(screen.quarterMode);
    CHECK(screen.quarterTitle == kFallTitle);
    CHECK(screen.quarterMoney.isEmpty());
    CHECK(screen.quarterLeft.isEmpty());
    CHECK(screen.weekLeft.isEmpty());
    CHECK(screen.weekLeftLabel.isEmpty());
    CHECK(screen.quarterPrompt == "Add your quarter money");
    CHECK(screen.quarterPromptHint == kMoneyHint);
}

TEST_CASE("quarter mode past the known quarters asks for dates, with the dates from the presets") {
    App app;
    quarterMode(app.model, 300000);
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2027, 7, d(2027, 7, 1));

    CHECK(screen.quarterMode);
    CHECK(screen.quarterTitle.isEmpty());  // no quarter holds today
    CHECK(screen.quarterMoney == "$3,000.00");
    CHECK(screen.quarterLeft.isEmpty());
    CHECK(screen.weekLeft.isEmpty());
    CHECK(screen.quarterPrompt == "Set your quarter dates");
    CHECK(screen.quarterPromptHint == kDatesHint);
}

TEST_CASE("custom dates that hold today show Your dates and the week figures") {
    App app;
    setPeriod(app.model, BudgetPeriodKind::Quarter, 102000, d(2027, 6, 11), d(2027, 9, 20));
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2027, 7, d(2027, 7, 1));

    CHECK(screen.quarterTitle == QString::fromUtf8("Your dates \xC2\xB7 Jun 11 to Sep 20"));
    CHECK(screen.quarterPrompt.isEmpty());
    CHECK(screen.weekLeft == "$83.02");  // 8302 cents
    CHECK(screen.weekLeftLabel == "Left to spend this week" + kDot + "Week 4 of 16");
}

TEST_CASE("Monthly mode leaves the quarter fields empty and keeps left to budget") {
    App app;
    setBills(app.model, 120000, {{"Rent", 65000}});
    QString error;
    REQUIRE(app.model.addBudget({"Food", 30000, d(2026, 12, 1), d(2026, 12, 31)}, &error));
    REQUIRE(app.model.addBudget({"Fun", 20000, d(2026, 12, 1), d(2026, 12, 31)}, &error));
    setPeriod(app.model, BudgetPeriodKind::Monthly, 300000);  // quarter money saved, not in use
    const BudgetMonthScreen screen = app.controller.budgetMonthScreen(2026, 12, d(2026, 12, 16));

    CHECK_FALSE(screen.quarterMode);
    CHECK(screen.quarterTitle.isEmpty());
    CHECK(screen.quarterMoney.isEmpty());
    CHECK(screen.quarterBills.isEmpty());
    CHECK(screen.quarterLeft.isEmpty());
    CHECK(screen.weekLeft.isEmpty());
    CHECK(screen.weekLeftLabel.isEmpty());
    CHECK(screen.quarterPrompt.isEmpty());
    CHECK(screen.quarterPromptHint.isEmpty());
    CHECK(screen.leftToBudget == "$50.00");  // 1200 - 650 - 500
    CHECK(screen.leftToBudgetLine == "$50.00 left to budget");
}

// ---- the controller: the month sheet ----

TEST_CASE("saveMonthPlan in quarter mode saves the quarter money and keeps the monthly money") {
    App app;
    setBills(app.model, 120000, {{"Rent", 65000}});
    MonthPlanEntry entry;
    entry.moneyText = "999";  // ignored in quarter mode
    entry.bills = {{"Rent", "700", ""}, {"Phone", "45", ""}};
    entry.quarter = QuarterPlanEntry{"3000", QDate(), QDate()};

    REQUIRE(app.controller.saveMonthPlan(entry));
    CHECK(app.model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
    REQUIRE(app.model.incomePlan().has_value());
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->billsCents() == 74500);  // the bills were saved with it
}

TEST_CASE("saveMonthPlan in quarter mode saves custom dates when they are sent") {
    App app;
    MonthPlanEntry entry;
    entry.quarter = QuarterPlanEntry{"1020", d(2027, 6, 11), d(2027, 9, 20)};
    REQUIRE(app.controller.saveMonthPlan(entry));
    CHECK(app.model.periodPlan().quarterMoneyCents == std::optional<qint64>(102000));
    CHECK(app.model.periodPlan().customStart == d(2027, 6, 11));
    CHECK(app.model.periodPlan().customEnd == d(2027, 9, 20));
}

TEST_CASE("saveMonthPlan in quarter mode refuses quarter money that is not an amount") {
    App app;
    quarterMode(app.model, 300000);
    MonthPlanEntry entry;
    entry.quarter = QuarterPlanEntry{"abc", QDate(), QDate()};
    CHECK_FALSE(app.controller.saveMonthPlan(entry));
    CHECK(app.model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
}

TEST_CASE("monthPlanForm carries the quarter fields as of today") {
    App app;
    quarterMode(app.model, 300000);
    const MonthPlanForm form = app.controller.monthPlanForm(d(2026, 10, 15));
    CHECK(form.quarter);
    CHECK(form.quarterMoney == "3000.00");
    CHECK(form.quarterTitle == kFallTitle);
    CHECK_FALSE(form.needsDates);
}

TEST_CASE("monthPlanForm asks for dates when no calendar quarter holds today") {
    App app;
    quarterMode(app.model, 300000);
    const MonthPlanForm form = app.controller.monthPlanForm(d(2027, 7, 1));
    CHECK(form.quarter);
    CHECK(form.needsDates);
    CHECK(form.quarterTitle.isEmpty());
    CHECK_FALSE(form.customStart.isValid());

    App withDates;
    setPeriod(withDates.model, BudgetPeriodKind::Quarter, 300000, d(2027, 6, 11), d(2027, 9, 20));
    const MonthPlanForm saved = withDates.controller.monthPlanForm(d(2027, 7, 1));
    CHECK(saved.needsDates);  // still no calendar quarter
    CHECK(saved.customStart == d(2027, 6, 11));
    CHECK(saved.customEnd == d(2027, 9, 20));
}

TEST_CASE("monthPlanForm in Monthly mode is not quarter mode and has no quarter money") {
    App app;
    setBills(app.model, 120000);
    const MonthPlanForm form = app.controller.monthPlanForm(d(2026, 10, 15));
    CHECK_FALSE(form.quarter);
    CHECK(form.quarterMoney.isEmpty());
    CHECK(form.monthlyMoney == "1200.00");
}

TEST_CASE("previewQuarter spreads the money left after prorated bills over the quarter's weeks") {
    // $5,000.00 and $930.00 a month in bills (3,190.00 over Fall): 500000 - 319000 = 181000.
    App app;
    const QuarterPreview preview = app.controller.previewQuarter(
        "5000", {{"Rent", "930", ""}}, QDate(), QDate(), d(2026, 10, 15));
    CHECK(preview.line == "$1,810.00 to spread over 16 weeks");
    CHECK(preview.detail == "$5,000.00" + kMinus + "$3,190.00 in bills for Fall 2026");
    CHECK_FALSE(preview.negative);
}

TEST_CASE("previewQuarter says how much more the bills are than the quarter money") {
    // $3,000.00 - $3,190.00 = -$190.00.
    App app;
    const QuarterPreview preview = app.controller.previewQuarter(
        "3000", {{"Rent", "930", ""}}, QDate(), QDate(), d(2026, 10, 15));
    CHECK(preview.line == "$190.00 more in bills than your quarter money");
    CHECK(preview.detail == "$3,000.00" + kMinus + "$3,190.00 in bills for Fall 2026");
    CHECK(preview.negative);
}

TEST_CASE("previewQuarter leaves the bills part out without bills") {
    App app;
    const QuarterPreview preview =
        app.controller.previewQuarter("3000", {}, QDate(), QDate(), d(2026, 10, 15));
    CHECK(preview.line == "$3,000.00 to spread over 16 weeks");
    CHECK(preview.detail.contains("Fall 2026"));
    CHECK_FALSE(preview.detail.contains("bills"));
    CHECK_FALSE(preview.negative);
}

TEST_CASE("previewQuarter is empty for an empty or unreadable amount") {
    App app;
    CHECK(app.controller.previewQuarter("", {}, QDate(), QDate(), d(2026, 10, 15)).line.isEmpty());
    CHECK(app.controller.previewQuarter("abc", {}, QDate(), QDate(), d(2026, 10, 15)).line.isEmpty());
}

TEST_CASE("previewQuarter needs valid custom dates past the known quarters") {
    App app;
    const QDate today = d(2027, 7, 1);
    // No dates, or end before start: nothing to preview.
    CHECK(app.controller.previewQuarter("1020", {}, QDate(), QDate(), today).line.isEmpty());
    CHECK(app.controller.previewQuarter("1020", {}, d(2027, 9, 20), d(2027, 6, 11), today).line.isEmpty());
    // Good dates: 16 weeks, nothing in bills.
    CHECK(app.controller.previewQuarter("1020", {}, d(2027, 6, 11), d(2027, 9, 20), today).line ==
          "$1,020.00 to spread over 16 weeks");
}

// ---- Home ----

TEST_CASE("Home's hero in quarter mode is today's share of this week's share of the quarter") {
    App app;
    quarterMode(app.model, 300000);
    const HomeScreen home = app.controller.homeScreen(d(2026, 9, 21));

    CHECK(home.heroHeading == "Left to spend today" + kDot + "Mon, Sep 21");
    CHECK(home.heroAmount == "$28.57");
    CHECK_FALSE(home.heroNegative);
    CHECK(home.heroDetail.isEmpty());
    CHECK(home.weekHeading.startsWith("Left to spend this week" + kDot));
    CHECK(home.weekHeading.contains("Sep 21"));
    CHECK(home.weekHeading.contains("26"));
    CHECK(home.weekAmount == "$171.42");
}

TEST_CASE("Home's hero is negative when more is spent today than today's share") {
    // Week 1 allowance 10000 * 6 / 105 -> 571; today's share floor(571 / 6) = 95; $200.00 spent
    // today leaves 95 - 20000 = -19905 for today and 571 - 20000 = -19429 for the week.
    App app;
    quarterMode(app.model, 10000);
    spend(app.model, "200", d(2026, 9, 21));
    const HomeScreen home = app.controller.homeScreen(d(2026, 9, 21));
    CHECK(home.heroAmount == "-$199.05");
    CHECK(home.heroNegative);
    CHECK(home.weekAmount == "-$194.29");
}

TEST_CASE("Home in quarter mode without quarter money keeps today's behaviour") {
    // The same budgets with Monthly and with Quarter-but-no-money must give the same hero.
    auto build = [](BudgetPeriodKind kind) {
        BudgetModel model;
        QString error;
        REQUIRE(model.addBudget({"Groceries", 30000, d(2026, 9, 1), d(2026, 9, 30)}, &error));
        setPeriod(model, kind, std::nullopt);
        BudgetController controller(model);
        return controller.homeScreen(d(2026, 9, 21));
    };
    const HomeScreen monthly = build(BudgetPeriodKind::Monthly);
    const HomeScreen quarterNoMoney = build(BudgetPeriodKind::Quarter);

    CHECK(quarterNoMoney.heroHeading == monthly.heroHeading);
    CHECK(quarterNoMoney.heroAmount == monthly.heroAmount);
    CHECK(quarterNoMoney.heroDetail == monthly.heroDetail);
    CHECK(quarterNoMoney.heroNegative == monthly.heroNegative);
    CHECK(quarterNoMoney.weekHeading == monthly.weekHeading);
    CHECK(quarterNoMoney.weekAmount == monthly.weekAmount);
    CHECK_FALSE(monthly.heroAmount.isEmpty());  // an active budget gives a real figure
}

TEST_CASE("Home in quarter mode after the known quarters keeps today's behaviour") {
    App quarter;
    quarterMode(quarter.model, 300000);
    App monthly;
    const HomeScreen a = quarter.controller.homeScreen(d(2027, 7, 1));
    const HomeScreen b = monthly.controller.homeScreen(d(2027, 7, 1));
    CHECK(a.heroHeading == b.heroHeading);
    CHECK(a.heroAmount == b.heroAmount);
    CHECK(a.heroDetail == b.heroDetail);
    CHECK(a.weekHeading == b.weekHeading);
    CHECK(a.weekAmount == b.weekAmount);
}

// ---- review fixes: custom dates in the preview, and quarter save skips the monthly question ----

TEST_CASE("previewQuarter with custom dates names the weeks and the first week's start") {
    // No calendar quarter holds Jun 12, 2027. Sun Jun 13 to Sat Sep 25 touches Jun 15 to Sep 20:
    // 15 weeks (Jun 13 + 15 * 7 days = Sep 26).
    App app;
    const QuarterPreview preview =
        app.controller.previewQuarter("3000", {}, d(2027, 6, 15), d(2027, 9, 20), d(2027, 6, 12));
    CHECK(preview.line == "$3,000.00 to spread over 15 weeks from Jun 15");
    CHECK_FALSE(preview.negative);
}

TEST_CASE("previewQuarter with custom dates that ended before today says to pick dates with today") {
    App app;
    const QuarterPreview preview =
        app.controller.previewQuarter("3000", {}, d(2027, 6, 11), d(2027, 9, 20), d(2027, 9, 25));
    CHECK(preview.line == "These dates ended Sep 20. Pick dates that include today.");
    CHECK(preview.negative);
}

TEST_CASE("quarter save with a bill in quarter mode saves right away without a budgets-no-longer-fit question") {
    // saveMonthPlan asks about the real current month, so the budgets sit in it. Custom dates
    // around today keep the quarter known whatever day the test runs. $1,000.00 monthly money
    // less a $200.00 bill and $900.00 of budgets would be -$100.00 in Monthly mode, but quarter
    // mode budgets by quarter, so nothing is asked.
    const QDate today = QDate::currentDate();
    const QDate monthStart(today.year(), today.month(), 1);
    const QDate monthEnd = monthStart.addMonths(1).addDays(-1);
    persistence_test::FakeDisplay display;
    App app;
    app.controller.setDisplay(&display);
    setBills(app.model, 100000);
    QString error;
    REQUIRE_MESSAGE(app.model.addBudget({"Food", 60000, monthStart, monthEnd}, &error), error.toStdString());
    REQUIRE_MESSAGE(app.model.addBudget({"Fun", 30000, monthStart, monthEnd}, &error), error.toStdString());
    setPeriod(app.model, BudgetPeriodKind::Quarter, std::nullopt, today.addDays(-30), today.addDays(60));
    REQUIRE(app.controller.budgetPeriod() == BudgetPeriodKind::Quarter);
    display.decisions.clear();

    MonthPlanEntry entry;
    entry.moneyText = "1000";
    entry.bills = {{"Phone", "200", ""}};
    entry.quarter = QuarterPlanEntry{"3000", QDate(), QDate()};

    CHECK(app.controller.saveMonthPlan(entry));
    CHECK(display.decisions.empty());
    REQUIRE(app.model.incomePlan().has_value());
    CHECK(app.model.incomePlan()->billsCents() == 20000);
    CHECK(app.model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
}

}  // TEST_SUITE
