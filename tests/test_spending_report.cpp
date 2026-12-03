// The Spending numbers: period steps, spend and income per step, spend by category, and
// percentages that add up to 100.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "SpendingReport.h"

namespace {
BudgetModel withIncome(qint64 incomeCents, QVector<FixedBill> bills = {}) {
    BudgetModel model;
    IncomePlan plan;
    plan.monthlyIncomeCents = incomeCents;
    plan.bills = bills;
    REQUIRE(model.setIncomePlan(plan));
    return model;
}

QVector<QPair<QDate, QDate>> ranges(const SpendingReport &report) {
    QVector<QPair<QDate, QDate>> found;
    for (const SpendingStep &step : report.steps) found.append({step.start, step.end});
    return found;
}
}  // namespace

TEST_CASE("Spending report: a week runs Sunday to Saturday, one step per day") {
    BudgetModel model;
    // Wednesday, December 2, 2026.
    const auto report = buildSpendingReport(model, PeriodKind::Week, QDate(2026, 12, 2));
    CHECK(report.start == QDate(2026, 11, 29));
    CHECK(report.end == QDate(2026, 12, 5));
    REQUIRE(report.steps.size() == 7);
    CHECK(report.steps.first().start == QDate(2026, 11, 29));
    CHECK(report.steps.last().end == QDate(2026, 12, 5));
}

TEST_CASE("Spending report: a week that starts on Sunday keeps that Sunday") {
    BudgetModel model;
    const auto report = buildSpendingReport(model, PeriodKind::Week, QDate(2026, 11, 29));
    CHECK(report.start == QDate(2026, 11, 29));
}

TEST_CASE("Spending report: a month's steps are the weeks that touch it, cut at its edges") {
    BudgetModel model;
    // December 2026 starts on a Tuesday and ends on a Thursday.
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2026, 12, 15));
    const QVector<QPair<QDate, QDate>> expected{
        {QDate(2026, 12, 1), QDate(2026, 12, 5)},
        {QDate(2026, 12, 6), QDate(2026, 12, 12)},
        {QDate(2026, 12, 13), QDate(2026, 12, 19)},
        {QDate(2026, 12, 20), QDate(2026, 12, 26)},
        {QDate(2026, 12, 27), QDate(2026, 12, 31)},
    };
    CHECK(ranges(report) == expected);
}

TEST_CASE("Spending report: February 2026 starts on a Sunday and has exactly four weeks") {
    BudgetModel model;
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2026, 2, 10));
    CHECK(report.steps.size() == 4);
    CHECK(report.end == QDate(2026, 2, 28));
}

TEST_CASE("Spending report: February in a leap year ends on the 29th") {
    BudgetModel model;
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2028, 2, 3));
    CHECK(report.end == QDate(2028, 2, 29));
    CHECK(report.steps.last().end == QDate(2028, 2, 29));
}

TEST_CASE("Spending report: a quarter has three month steps and a year has twelve") {
    BudgetModel model;
    const auto quarter = buildSpendingReport(model, PeriodKind::Quarter, QDate(2026, 11, 5));
    CHECK(quarter.start == QDate(2026, 10, 1));
    CHECK(quarter.end == QDate(2026, 12, 31));
    CHECK(quarter.steps.size() == 3);
    CHECK(quarter.steps.at(1).start == QDate(2026, 11, 1));
    CHECK(quarter.steps.at(1).end == QDate(2026, 11, 30));

    const auto year = buildSpendingReport(model, PeriodKind::Year, QDate(2026, 6, 1));
    CHECK(year.start == QDate(2026, 1, 1));
    CHECK(year.end == QDate(2026, 12, 31));
    CHECK(year.steps.size() == 12);
}

TEST_CASE("Spending report: spend per step is exact, fractional cents included") {
    BudgetModel model;
    REQUIRE(model.addExpense(QStringLiteral("10.005"), QDate(2026, 12, 1), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("0.001"), QDate(2026, 12, 5), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("4.50"), QDate(2026, 12, 6), QStringLiteral("Transport")));
    REQUIRE(model.addExpense(QStringLiteral("99"), QDate(2026, 11, 30), QStringLiteral("Transport")));
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2026, 12, 1));
    CHECK(report.steps.at(0).spend.toDollarsString() == QStringLiteral("10.006"));
    CHECK(report.steps.at(1).spend == 450);
    CHECK(report.steps.at(2).spend == 0);
}

TEST_CASE("Spending report: no income plan leaves income empty") {
    BudgetModel model;
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2026, 12, 1));
    for (const SpendingStep &step : report.steps) CHECK_FALSE(step.incomeCents.has_value());
}

TEST_CASE("Spending report: income spreads over the days and adds back up to the month") {
    const BudgetModel model = withIncome(310000);  // $3,100 in a 31-day month: $100 a day
    const auto report = buildSpendingReport(model, PeriodKind::Month, QDate(2026, 12, 1));
    CHECK(*report.steps.at(0).incomeCents == 50000);  // 5 days
    qint64 total = 0;
    for (const SpendingStep &step : report.steps) total += *step.incomeCents;
    CHECK(total == 310000);
}

TEST_CASE("Spending report: spreading is exact for whole months and rounds partial ones") {
    CHECK(spreadMonthly(120000, QDate(2026, 11, 1), QDate(2026, 11, 30)) == 120000);
    CHECK(spreadMonthly(120000, QDate(2026, 10, 1), QDate(2026, 12, 31)) == 360000);
    // $1,000 over one day of a 30-day month is 3,333.33 cents, rounded to 3,333.
    CHECK(spreadMonthly(100000, QDate(2026, 11, 1), QDate(2026, 11, 1)) == 3333);
    // One day of a 31-day month is 3,225.81 cents, rounded up to 3,226.
    CHECK(spreadMonthly(100000, QDate(2026, 12, 1), QDate(2026, 12, 1)) == 3226);
    // Two days of a 3-day share each side of a month edge: Nov 30 and Dec 1.
    CHECK(spreadMonthly(300000, QDate(2026, 11, 30), QDate(2026, 12, 1)) == 10000 + 9677);
}

TEST_CASE("Spending by category: largest first, uncategorized named, other dates left out") {
    BudgetModel model;
    REQUIRE(model.addExpense(QStringLiteral("5"), QDate(2026, 12, 2), QStringLiteral("Transport")));
    REQUIRE(model.addExpense(QStringLiteral("30"), QDate(2026, 12, 3), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("12"), QDate(2026, 12, 4), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("8"), QDate(2026, 12, 4)));
    REQUIRE(model.addExpense(QStringLiteral("500"), QDate(2027, 1, 1), QStringLiteral("Transport")));
    const auto split = spendByCategory(model, QDate(2026, 12, 1), QDate(2026, 12, 31), true);
    REQUIRE(split.size() == 3);
    CHECK(split.at(0).category == QStringLiteral("Groceries"));
    CHECK(split.at(0).spend == 4200);
    CHECK(split.at(1).category == QStringLiteral("Uncategorized"));
    CHECK(split.at(2).category == QStringLiteral("Transport"));
}

TEST_CASE("Spending by category: bills join as one entry only when asked") {
    BudgetModel model = withIncome(100000, {{QStringLiteral("Rent"), 60000}, {QStringLiteral("Phone"), 5000}});
    REQUIRE(model.addExpense(QStringLiteral("20"), QDate(2026, 11, 3), QStringLiteral("Groceries")));
    const auto with = spendByCategory(model, QDate(2026, 11, 1), QDate(2026, 11, 30), true);
    REQUIRE(with.size() == 2);
    CHECK(with.at(0).category == QStringLiteral("Bills"));
    CHECK(with.at(0).isBills);
    CHECK(with.at(0).spend == 65000);
    const auto without = spendByCategory(model, QDate(2026, 11, 1), QDate(2026, 11, 30), false);
    REQUIRE(without.size() == 1);
    CHECK_FALSE(without.at(0).isBills);
}

TEST_CASE("Rounded percents add up to 100 and favour the largest remainders") {
    const QVector<int> thirds = roundedPercents({DecimalCents(100), DecimalCents(100), DecimalCents(100)});
    CHECK(thirds == QVector<int>{34, 33, 33});
    const QVector<int> mixed = roundedPercents({DecimalCents(6650), DecimalCents(2210), DecimalCents(1140)});
    int sum = 0;
    for (int value : mixed) sum += value;
    CHECK(sum == 100);
    CHECK(roundedPercents({DecimalCents(0), DecimalCents(0)}) == QVector<int>{0, 0});
    CHECK(roundedPercents({}).isEmpty());
}

TEST_CASE("Shifting a period moves by whole periods") {
    CHECK(shiftPeriod(PeriodKind::Month, QDate(2026, 12, 15), -1) == QDate(2026, 11, 1));
    CHECK(shiftPeriod(PeriodKind::Quarter, QDate(2026, 12, 15), 1) == QDate(2027, 1, 1));
    CHECK(shiftPeriod(PeriodKind::Year, QDate(2026, 12, 15), -1) == QDate(2025, 1, 1));
    CHECK(shiftPeriod(PeriodKind::Week, QDate(2026, 12, 2), -1) == QDate(2026, 11, 22));
}

TEST_CASE("Spending screen: a month with income, bills, and a selected week") {
    BudgetModel model = withIncome(310000, {{QStringLiteral("Rent"), 62000}});
    REQUIRE(model.addExpense(QStringLiteral("40"), QDate(2026, 12, 2), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("10"), QDate(2026, 12, 8), QStringLiteral("Transport")));
    BudgetController controller(model);

    const SpendingScreen month = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    CHECK(month.title == QStringLiteral("December 2026"));
    CHECK(month.selectionTitle == QStringLiteral("December 2026"));
    REQUIRE(month.bars.size() == 5);
    CHECK(month.bars.at(1).label == QStringLiteral("6"));
    CHECK(month.bars.at(1).period == QStringLiteral("Dec 6–12"));
    CHECK(month.hasIncome);
    CHECK(month.income == QStringLiteral("$3,100.00"));
    CHECK(month.spend == QStringLiteral("$50.00"));
    // $3,100 income - $50 spent - $620 rent.
    CHECK(month.net == QStringLiteral("$2,430.00"));
    CHECK_FALSE(month.netNegative);
    REQUIRE(month.slices.size() == 3);
    CHECK(month.slices.at(0).category == QStringLiteral("Bills"));
    CHECK(month.slices.at(0).percent == QStringLiteral("93%"));
    CHECK(month.breakdownLabel == QStringLiteral("Total in December"));
    CHECK(month.breakdownTotal == QStringLiteral("$670.00"));
    for (const SpendingBar &bar : month.bars) {
        CHECK(bar.spendFraction >= 0);
        CHECK(bar.incomeFraction <= 1.0);
    }

    const SpendingScreen week = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15), 1, false);
    CHECK(week.selected == 1);
    CHECK(week.selectionTitle == QStringLiteral("Dec 6–12"));
    CHECK(week.spend == QStringLiteral("$10.00"));
    CHECK(week.income == QStringLiteral("$700.00"));  // 7 days at $100
    CHECK(week.net == QStringLiteral("$690.00"));     // bills left out
    REQUIRE(week.slices.size() == 1);
    CHECK(week.slices.at(0).category == QStringLiteral("Transport"));
    CHECK(week.slices.at(0).percent == QStringLiteral("100%"));
}

TEST_CASE("Spending screen: an allowance student gets no income or net, and a bad selection means the whole period") {
    BudgetModel model;
    REQUIRE(model.addExpense(QStringLiteral("25"), QDate(2026, 11, 10), QStringLiteral("Dining out")));
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Quarter, QDate(2026, 11, 10), 7);
    CHECK(screen.title == QStringLiteral("Q4 2026"));
    CHECK(screen.selected == -1);
    CHECK_FALSE(screen.hasIncome);
    CHECK(screen.income.isEmpty());
    CHECK(screen.net.isEmpty());
    CHECK(screen.hasSpending);
    CHECK(screen.bars.at(1).label == QStringLiteral("Nov"));
    CHECK(screen.bars.at(1).spendFraction > 0.5);
    CHECK(screen.bars.at(1).income.isEmpty());
}

TEST_CASE("Spending screen: spending more than income shows a negative net") {
    BudgetModel model = withIncome(3000);  // $30 a month
    REQUIRE(model.addExpense(QStringLiteral("45.50"), QDate(2026, 11, 10)));
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 11, 1));
    CHECK(screen.net == QStringLiteral("-$15.50"));
    CHECK(screen.netNegative);
    CHECK(screen.slices.at(0).category == QStringLiteral("Uncategorized"));
}

TEST_CASE("Spending screen: an empty week has no spending and zero-height bars") {
    BudgetModel model;
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Week, QDate(2026, 12, 2));
    CHECK(screen.title == QStringLiteral("Nov 29–Dec 5"));
    CHECK(screen.bars.first().label == QStringLiteral("Sun"));
    CHECK_FALSE(screen.hasSpending);
    CHECK(screen.slices.isEmpty());
    for (const SpendingBar &bar : screen.bars) CHECK(bar.spendFraction == 0);
}

TEST_CASE("Spending report: the weeks of a month add up to exactly the monthly income") {
    // $1,200 over 31 days doesn't divide evenly; rounding each week on its own came to $1,200.01.
    const BudgetModel model = withIncome(120000);
    for (const QDate month : {QDate(2026, 12, 1), QDate(2026, 2, 1), QDate(2028, 2, 1), QDate(2026, 11, 1)}) {
        const auto report = buildSpendingReport(model, PeriodKind::Month, month);
        qint64 total = 0;
        for (const SpendingStep &step : report.steps) total += *step.incomeCents;
        CHECK(total == 120000);
    }
    const auto week = buildSpendingReport(model, PeriodKind::Week, QDate(2026, 12, 2));
    qint64 days = 0;
    for (const SpendingStep &step : week.steps) days += *step.incomeCents;
    CHECK(days == spreadMonthly(120000, week.start, week.end));
}

TEST_CASE("Spending report: a category whose expenses add up to nothing is left out") {
    BudgetModel model;
    REQUIRE(model.addExpense(QStringLiteral("0"), QDate(2026, 12, 1), QStringLiteral("Groceries")));
    REQUIRE(model.addExpense(QStringLiteral("4.50"), QDate(2026, 12, 2), QStringLiteral("Transport")));
    const auto totals = spendByCategory(model, QDate(2026, 12, 1), QDate(2026, 12, 31), false);
    REQUIRE(totals.size() == 1);
    CHECK(totals.at(0).category == QStringLiteral("Transport"));
}
