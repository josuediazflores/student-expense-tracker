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
    plan.monthlyMoneyCents = incomeCents;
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

TEST_CASE("Budget spending chart: uses category and inclusive dates without counting overlaps twice") {
    BudgetModel model = withIncome(150000, {{QStringLiteral("Rent"), 90000, 1}});
    const QDate december(2026, 12, 1);
    REQUIRE(model.addBudget({"Groceries", 4000, december, december.addDays(5)}));
    REQUIRE(model.restoreBudget({"Groceries", 3000, december.addDays(2), december.addDays(8)}));
    REQUIRE(model.addBudget({"Transport", 3000, december.addMonths(-1), december.addDays(-1)}));
    REQUIRE(model.addExpense("2.50", december, "Groceries"));
    REQUIRE(model.addExpense("4.00", december.addDays(3), "groceries"));
    REQUIRE(model.addExpense("1.00", december.addDays(5), "Groceries"));
    REQUIRE(model.addExpense("3.00", december.addDays(8), "Groceries"));
    REQUIRE(model.addExpense("18.00", december.addDays(9), "Groceries"));
    REQUIRE(model.addExpense("28.00", december, "Transport"));
    BudgetController controller(model);

    const auto choices = controller.spendingChartBudgets(SpendingPeriod::Month, december);
    REQUIRE(choices.size() == 2);
    CHECK(choices.at(0).label != choices.at(1).label);
    const auto all = controller.budgetSpendingChart(SpendingPeriod::Month, december, -1, std::nullopt);
    REQUIRE(all.steps.size() == 5);
    CHECK(all.steps.at(0).amount == "$6.50");
    CHECK(all.steps.at(1).amount == "$4.00");
    CHECK(all.amount == "$10.50");
    CHECK(controller.budgetSpendingChart(SpendingPeriod::Month, december, -1, choices.at(0)).amount ==
          "$7.50");
    CHECK(controller.budgetSpendingChart(SpendingPeriod::Month, december, -1, choices.at(1)).amount ==
          "$8.00");
    CHECK(controller.budgetSpendingChart(SpendingPeriod::Month, december, 1, choices.at(0)).amount ==
          "$1.00");
    CHECK(controller.spendingScreen(SpendingPeriod::Month, december).spend == "$56.50");
    const auto progress = controller.budgetMonthScreen(2026, 12, december, BudgetSpendScope::BudgetedExpenses);
    CHECK(progress.budgeted == "$70.00");
    CHECK(progress.spent == "$10.50");
    CHECK(progress.leftToSpend == "$59.50");
    CHECK(progress.spentFraction == doctest::Approx(0.15));
    CHECK(controller.budgetMonthScreen(2026, 12, december).spent == "$56.50");
}

TEST_CASE("Budget spending chart: a period without budgets still shows its time steps") {
    BudgetModel model;
    const QDate december(2026, 12, 1);
    REQUIRE(model.addExpense("8.00", december, "Groceries"));
    BudgetController controller(model);
    CHECK(controller.spendingChartBudgets(SpendingPeriod::Week, december).isEmpty());
    const auto chart = controller.budgetSpendingChart(SpendingPeriod::Week, december, -1, std::nullopt);
    REQUIRE(chart.steps.size() == 7);
    CHECK(chart.amount == "$0.00");
    for (const auto &step : chart.steps) {
        CHECK(step.amount == "$0.00");
        CHECK(step.value == 0.0);
    }
}

TEST_CASE("Budget spending chart: quarters and years combine budgets by category within their dates") {
    BudgetModel model;
    const QDate november(2026, 11, 1);
    const QDate december(2026, 12, 1);
    const QDate march(2026, 3, 1);
    REQUIRE(model.addBudget({"Groceries", 7500, november, december.addDays(-1)}));
    REQUIRE(model.addBudget({"Groceries", 10000, december, december.addDays(30)}));
    REQUIRE(model.restoreBudget({"Groceries", 2500, november.addDays(24), december.addDays(7)}));
    REQUIRE(model.addBudget({"Groceries", 5000, march, march.addDays(30)}));
    REQUIRE(model.addBudget({"Transport", 3000, november, december.addDays(-1)}));
    REQUIRE(model.addExpense("8.00", november.addDays(26), "Groceries"));
    REQUIRE(model.addExpense("12.00", december.addDays(3), "Groceries"));
    REQUIRE(model.addExpense("15.00", march, "Groceries"));
    REQUIRE(model.addExpense("40.00", november, "Dining out"));
    BudgetController controller(model);

    const auto choices = controller.spendingChartBudgets(SpendingPeriod::Quarter, december);
    REQUIRE(choices.size() == 2);
    CHECK(choices.first().label == "Groceries");
    CHECK(choices.first().grouped);
    const auto quarter = controller.groupedBudgetChart(SpendingPeriod::Quarter, december);
    REQUIRE(quarter.categories.size() == 2);
    CHECK(quarter.categories.first().totals.budgeted == "$200.00");
    CHECK(quarter.categories.first().totals.spent == "$20.00");
    CHECK(quarter.totals.budgeted == "$230.00");
    CHECK(quarter.totals.balance == "$210.00");
    const auto chart = controller.budgetSpendingChart(SpendingPeriod::Quarter, december, -1, choices.first());
    REQUIRE(chart.steps.size() == 3);
    CHECK(chart.steps.at(1).amount == "$8.00");
    CHECK(chart.steps.at(2).amount == "$12.00");

    const auto year = controller.groupedBudgetChart(SpendingPeriod::Year, december);
    REQUIRE(year.categories.size() == 2);
    CHECK(year.categories.first().totals.budgeted == "$250.00");
    CHECK(year.categories.first().totals.spent == "$35.00");
    CHECK(year.totals.budgeted == "$280.00");
    CHECK(year.totals.spent == "$35.00");
    CHECK(controller.spendingChartBudgets(SpendingPeriod::Month, december).size() == 2);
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

// ---- Averages, comparisons, and the compare screen ----

namespace {
void spend(BudgetModel &model, const char *dollars, const QDate &date, const char *category) {
    REQUIRE(model.addExpense(QString::fromLatin1(dollars), date, QString::fromLatin1(category)));
}

const SpendingSlice *sliceNamed(const SpendingScreen &screen, const QString &category) {
    for (const SpendingSlice &slice : screen.slices)
        if (slice.category == category) return &slice;
    return nullptr;
}

CategorySpend entry(const char *name, qint64 cents, bool isBills = false) {
    CategorySpend spend;
    spend.category = QString::fromLatin1(name);
    spend.spend = DecimalCents(cents);
    spend.isBills = isBills;
    return spend;
}

// Earlier months: October and November 2026. December 2026 is the current period.
// Averages: Groceries $80.00, Transport $20.00, Misc $10.00 (total $110.00).
// December: Groceries $122.00, Transport $2.00, Dining out $15.00 (new), Misc $10.00 (same).
BudgetModel twoMonthsThenDecember() {
    BudgetModel model;
    spend(model, "100", QDate(2026, 11, 5), "Groceries");
    spend(model, "20", QDate(2026, 11, 6), "Transport");
    spend(model, "10", QDate(2026, 11, 7), "Misc");
    spend(model, "60", QDate(2026, 10, 5), "Groceries");
    spend(model, "20", QDate(2026, 10, 6), "Transport");
    spend(model, "10", QDate(2026, 10, 7), "Misc");
    spend(model, "122", QDate(2026, 12, 2), "Groceries");
    spend(model, "2", QDate(2026, 12, 3), "Transport");
    spend(model, "15", QDate(2026, 12, 4), "Dining out");
    spend(model, "10", QDate(2026, 12, 5), "Misc");
    return model;
}
}  // namespace

TEST_CASE("Spending average: no earlier spending means not enough history") {
    BudgetModel empty;
    const SpendingAverage none = averageSpending(empty, PeriodKind::Month, QDate(2026, 12, 15), true);
    CHECK(none.periods == 0);
    CHECK(none.categories.isEmpty());
    CHECK(none.total == 0);

    BudgetModel onlyNow;
    spend(onlyNow, "50", QDate(2026, 12, 2), "Groceries");
    const SpendingAverage current = averageSpending(onlyNow, PeriodKind::Month, QDate(2026, 12, 15), true);
    CHECK(current.periods == 0);
    CHECK(current.categories.isEmpty());
    CHECK(current.total == 0);
}

TEST_CASE("Spending average: skips periods with no spending instead of counting them as zero") {
    BudgetModel model;
    spend(model, "30", QDate(2026, 11, 10), "Groceries");
    spend(model, "60", QDate(2026, 9, 10), "Groceries");  // October has nothing
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 2);
    REQUIRE(average.categories.size() == 1);
    CHECK(average.categories.at(0).category == QStringLiteral("Groceries"));
    CHECK(average.categories.at(0).spend == 4500);
    CHECK(average.total == 4500);
}

TEST_CASE("Spending average: uses only the last six periods with spending") {
    BudgetModel model;
    // January to May: $1,000 each. June to November: $100 each. Only June to November count.
    for (int month = 1; month <= 5; ++month) spend(model, "1000", QDate(2026, month, 10), "Groceries");
    for (int month = 6; month <= 11; ++month) spend(model, "100", QDate(2026, month, 10), "Groceries");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 6);
    REQUIRE(average.categories.size() == 1);
    CHECK(average.categories.at(0).spend == 10000);
    CHECK(average.total == 10000);
}

TEST_CASE("Spending average: counts fewer than six when the history is shorter") {
    BudgetModel model;
    spend(model, "100", QDate(2026, 10, 10), "Groceries");
    spend(model, "50", QDate(2026, 11, 10), "Groceries");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 2);
    CHECK(average.total == 7500);
}

TEST_CASE("Spending average: the current period is excluded") {
    BudgetModel model;
    spend(model, "30", QDate(2026, 11, 10), "Groceries");
    spend(model, "500", QDate(2026, 12, 10), "Groceries");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 1);
    REQUIRE(average.categories.size() == 1);
    CHECK(average.categories.at(0).spend == 3000);
    CHECK(average.total == 3000);
}

TEST_CASE("Spending average: a category missing from some periods is divided by all counted periods") {
    BudgetModel model;
    spend(model, "30", QDate(2026, 11, 10), "Groceries");
    spend(model, "10", QDate(2026, 11, 11), "Transport");
    spend(model, "30", QDate(2026, 10, 10), "Groceries");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 2);
    REQUIRE(average.categories.size() == 2);
    CHECK(average.categories.at(0).category == QStringLiteral("Groceries"));
    CHECK(average.categories.at(0).spend == 3000);
    CHECK(average.categories.at(1).category == QStringLiteral("Transport"));
    CHECK(average.categories.at(1).spend == 500);
    CHECK(average.total == 3500);
}

TEST_CASE("Spending average: rounds a 1/3 cent split to the nearest cent") {
    // $3.33 + $3.33 + $3.34 over three months is 1,000 cents; a third of it is 333.33 cents.
    BudgetModel model;
    spend(model, "3.33", QDate(2026, 9, 10), "Groceries");
    spend(model, "3.33", QDate(2026, 10, 10), "Groceries");
    spend(model, "3.34", QDate(2026, 11, 10), "Groceries");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 3);
    REQUIRE(average.categories.size() == 1);
    CHECK(average.categories.at(0).spend == 333);
    CHECK(average.total == 333);
}

TEST_CASE("Spending average: averageCents rounds half away from zero") {
    CHECK(averageCents(DecimalCents(1000), 3) == 333);
    CHECK(averageCents(DecimalCents(2000), 3) == 667);
    CHECK(averageCents(DecimalCents(1001), 2) == 501);
    CHECK(averageCents(DecimalCents(-1001), 2) == -501);
    CHECK(averageCents(DecimalCents(1000), 4) == 250);
    CHECK(averageCents(DecimalCents(0), 5) == 0);

    BudgetModel model;
    spend(model, "1.005", QDate(2026, 11, 10), "Groceries");  // 100.5 cents
    CHECK(averageCents(model.expenses().first().amountCents, 1) == 101);
}

TEST_CASE("Spending average: includes bills spread over each period when asked") {
    BudgetModel model = withIncome(100000, {{QStringLiteral("Rent"), 60000}});
    spend(model, "20", QDate(2026, 11, 10), "Groceries");
    spend(model, "40", QDate(2026, 10, 10), "Groceries");

    const SpendingAverage with = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), true);
    CHECK(with.periods == 2);
    REQUIRE(with.categories.size() == 2);
    CHECK(with.categories.at(0).category == QStringLiteral("Bills"));
    CHECK(with.categories.at(0).isBills);
    CHECK(with.categories.at(0).spend == 60000);
    CHECK(with.categories.at(1).category == QStringLiteral("Groceries"));
    CHECK(with.categories.at(1).spend == 3000);
    CHECK(with.total == 63000);

    const SpendingAverage without = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(without.periods == 2);
    REQUIRE(without.categories.size() == 1);
    CHECK(without.categories.at(0).category == QStringLiteral("Groceries"));
    CHECK(without.total == 3000);
}

TEST_CASE("Spending average: bills alone don't make a period count as having spending") {
    BudgetModel model = withIncome(100000, {{QStringLiteral("Rent"), 60000}});
    spend(model, "20", QDate(2026, 10, 10), "Groceries");  // November has only bills
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), true);
    CHECK(average.periods == 1);
}

TEST_CASE("Spending average: the total is the mean of period totals, not the rows added up") {
    // Each category averages 0.5 cent, which rounds up to 1 cent, but the periods themselves
    // total 1 cent each, so the average period total is 1 cent (not 2).
    BudgetModel model;
    spend(model, "0.01", QDate(2026, 11, 10), "Groceries");
    spend(model, "0.01", QDate(2026, 10, 10), "Transport");
    const SpendingAverage average = averageSpending(model, PeriodKind::Month, QDate(2026, 12, 15), false);
    CHECK(average.periods == 2);
    REQUIRE(average.categories.size() == 2);
    CHECK(average.categories.at(0).spend == 1);
    CHECK(average.categories.at(1).spend == 1);
    CHECK(average.total == 1);
}

TEST_CASE("Spending average: weeks average the weeks before this one") {
    BudgetModel model;
    spend(model, "10", QDate(2026, 11, 24), "Groceries");  // week of Nov 22
    spend(model, "30", QDate(2026, 11, 17), "Groceries");  // week of Nov 15
    spend(model, "99", QDate(2026, 12, 2), "Groceries");   // this week
    const SpendingAverage average = averageSpending(model, PeriodKind::Week, QDate(2026, 12, 2), false);
    CHECK(average.periods == 2);
    CHECK(average.total == 2000);
}

TEST_CASE("Spending compare: shows more, less, and the difference") {
    const auto changes = compareSpending({entry("Groceries", 5000), entry("Transport", 1000)},
                                         {entry("Groceries", 3000), entry("Transport", 2800)});
    REQUIRE(changes.size() == 2);
    CHECK(changes.at(0).category == QStringLiteral("Groceries"));
    CHECK(changes.at(0).current == 5000);
    CHECK(changes.at(0).other == 3000);
    CHECK(changes.at(0).difference() == 2000);
    CHECK_FALSE(changes.at(0).isNew());
    CHECK(changes.at(1).category == QStringLiteral("Transport"));
    CHECK(changes.at(1).difference() == -1800);
    CHECK_FALSE(changes.at(1).isNew());
}

TEST_CASE("Spending compare: a category the other side didn't have is New") {
    const auto changes = compareSpending({entry("Groceries", 3000), entry("Dining out", 1500)},
                                         {entry("Groceries", 3000)});
    REQUIRE(changes.size() == 2);
    CHECK(changes.at(0).category == QStringLiteral("Dining out"));
    CHECK(changes.at(0).isNew());
    CHECK(changes.at(0).other == 0);
    CHECK(changes.at(0).difference() == 1500);
    CHECK(changes.at(1).category == QStringLiteral("Groceries"));
    CHECK(changes.at(1).difference() == 0);
    CHECK_FALSE(changes.at(1).isNew());
}

TEST_CASE("Spending compare: a category spent before but not now shows less") {
    const auto changes = compareSpending({entry("Groceries", 3000)},
                                         {entry("Groceries", 3000), entry("Transport", 1800)});
    REQUIRE(changes.size() == 2);
    CHECK(changes.at(0).category == QStringLiteral("Transport"));
    CHECK(changes.at(0).current == 0);
    CHECK(changes.at(0).other == 1800);
    CHECK(changes.at(0).difference() == -1800);
    CHECK_FALSE(changes.at(0).isNew());
}

TEST_CASE("Spending compare: sorted by the size of the change, ties by name") {
    const auto changes = compareSpending(
        {entry("Zed", 1500), entry("Alpha", 500), entry("Big", 1900), entry("Flat", 700)},
        {entry("Zed", 1000), entry("Alpha", 1000), entry("Big", 1000), entry("Flat", 700)});
    REQUIRE(changes.size() == 4);
    CHECK(changes.at(0).category == QStringLiteral("Big"));    // +900
    CHECK(changes.at(1).category == QStringLiteral("Alpha"));  // -500, tie with Zed
    CHECK(changes.at(2).category == QStringLiteral("Zed"));    // +500
    CHECK(changes.at(3).category == QStringLiteral("Flat"));   // 0
}

TEST_CASE("Spending compare: the Bills entry keeps its flag from either side") {
    const auto changes = compareSpending({entry("Bills", 60000, true)}, {});
    REQUIRE(changes.size() == 1);
    CHECK(changes.at(0).isBills);
    CHECK(changes.at(0).isNew());
    const auto fromOther = compareSpending({}, {entry("Bills", 60000, true)});
    REQUIRE(fromOther.size() == 1);
    CHECK(fromOther.at(0).isBills);
}

TEST_CASE("Spending compare: nothing on either side gives nothing") {
    CHECK(compareSpending({}, {}).isEmpty());
}

TEST_CASE("Spending screen: compare vs. average shows more, less, same, and New") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsAverage);
    CHECK(screen.compare == SpendingCompare::VsAverage);
    CHECK(screen.compareAvailable);
    CHECK_FALSE(screen.notEnoughHistory);
    REQUIRE(screen.slices.size() == 4);

    const SpendingSlice *groceries = sliceNamed(screen, QStringLiteral("Groceries"));
    const SpendingSlice *transport = sliceNamed(screen, QStringLiteral("Transport"));
    const SpendingSlice *dining = sliceNamed(screen, QStringLiteral("Dining out"));
    const SpendingSlice *misc = sliceNamed(screen, QStringLiteral("Misc"));
    REQUIRE(groceries);
    REQUIRE(transport);
    REQUIRE(dining);
    REQUIRE(misc);
    CHECK(groceries->amount == QStringLiteral("$122.00"));
    CHECK(groceries->change == QStringLiteral("+$42.00 more"));
    CHECK(transport->amount == QStringLiteral("$2.00"));
    CHECK(transport->change == QStringLiteral("$18.00 less"));
    CHECK(dining->amount == QStringLiteral("$15.00"));
    CHECK(dining->change == QStringLiteral("New"));
    CHECK(misc->change == QStringLiteral("Same"));

    // Largest change first; bar lengths are each amount against the largest amount on either
    // side of any row (Groceries' $122.00), so December's bars and the average's share a scale.
    CHECK(screen.slices.at(0).category == QStringLiteral("Groceries"));
    CHECK(groceries->fraction == doctest::Approx(1.0));
    CHECK(transport->fraction == doctest::Approx(2.0 / 122.0));
    CHECK(dining->fraction == doctest::Approx(15.0 / 122.0));
    CHECK(misc->fraction == doctest::Approx(10.0 / 122.0));
    CHECK(groceries->otherFraction == doctest::Approx(80.0 / 122.0));
    CHECK(transport->otherFraction == doctest::Approx(20.0 / 122.0));
    CHECK(dining->otherFraction == doctest::Approx(0.0));
    CHECK(misc->otherFraction == doctest::Approx(10.0 / 122.0));

    // December $149.00 against an average month of $110.00.
    CHECK(screen.compareTotal == QStringLiteral("+$39.00 more than average"));
}

TEST_CASE("Spending screen: compare vs. average total says less when spending is lower") {
    BudgetModel model;
    spend(model, "100", QDate(2026, 11, 5), "Groceries");
    spend(model, "100", QDate(2026, 10, 5), "Groceries");
    spend(model, "50", QDate(2026, 12, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsAverage);
    CHECK(screen.compareTotal == QStringLiteral("$50.00 less than average"));
    REQUIRE(screen.slices.size() == 1);
    CHECK(screen.slices.at(0).change == QStringLiteral("$50.00 less"));
}

TEST_CASE("Spending screen: compare vs. average uses the average total") {
    // Three earlier months of $1.00 each in a different category: every row averages to
    // $0.33, the rows round up to $0.01 apiece, but the average month is exactly $1.00.
    BudgetModel model;
    spend(model, "1", QDate(2026, 9, 5), "Groceries");
    spend(model, "1", QDate(2026, 10, 5), "Transport");
    spend(model, "1", QDate(2026, 11, 5), "Other");
    spend(model, "1", QDate(2026, 12, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsAverage);
    CHECK(screen.compareTotal == QStringLiteral("Same as average"));
}

TEST_CASE("Spending screen: compare average lists the averaged categories") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::Average);
    CHECK(screen.compare == SpendingCompare::Average);
    CHECK(screen.compareAvailable);
    CHECK_FALSE(screen.notEnoughHistory);
    CHECK(screen.compareNote == QStringLiteral("Average of the last 2 months with spending"));
    CHECK(screen.compareTotal == QStringLiteral("$110.00"));
    REQUIRE(screen.slices.size() == 3);
    CHECK(screen.slices.at(0).category == QStringLiteral("Groceries"));
    CHECK(screen.slices.at(0).amount == QStringLiteral("$80.00"));
    CHECK(screen.slices.at(0).percent == QStringLiteral("73%"));
    CHECK(screen.slices.at(0).change.isEmpty());
    CHECK(screen.slices.at(0).fraction == doctest::Approx(80.0 / 110.0));
    CHECK(screen.slices.at(1).category == QStringLiteral("Transport"));
    CHECK(screen.slices.at(1).amount == QStringLiteral("$20.00"));
    CHECK(screen.slices.at(1).fraction == doctest::Approx(20.0 / 110.0));
}

TEST_CASE("Spending screen: compare average with one earlier period uses the singular unit") {
    BudgetModel model;
    spend(model, "30", QDate(2026, 11, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::Average);
    CHECK(screen.compareNote == QStringLiteral("Average of the last 1 month with spending"));
}

TEST_CASE("Spending screen: compare average names the unit of the period") {
    BudgetModel model;
    spend(model, "10", QDate(2026, 11, 24), "Groceries");
    spend(model, "30", QDate(2026, 11, 17), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Week, QDate(2026, 12, 2), -1, true, SpendingCompare::Average);
    CHECK(screen.compareNote == QStringLiteral("Average of the last 2 weeks with spending"));
}

TEST_CASE("Spending screen: compare with not enough history says so and lists nothing") {
    BudgetModel model;
    spend(model, "50", QDate(2026, 12, 2), "Groceries");  // only the current month
    BudgetController controller(model);
    for (const SpendingCompare compare : {SpendingCompare::Average, SpendingCompare::VsAverage}) {
        const SpendingScreen screen = controller.spendingScreen(
            SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, compare);
        CHECK(screen.notEnoughHistory);
        CHECK(screen.compareNote == QStringLiteral("Not enough history yet"));
        CHECK(screen.slices.isEmpty());
    }
}

TEST_CASE("Spending chart: purchases in the same week still make separate category slices") {
    BudgetModel model = withIncome(95000, {{QStringLiteral("Rent"), 44500, 1}});
    const QDate day(2026, 12, 3);
    REQUIRE(model.addExpense("55.00", day, "Groceries"));
    REQUIRE(model.addExpense("55.00", day, "Groceries"));
    REQUIRE(model.addExpense("30.00", day, "Dining out"));
    REQUIRE(model.addExpense("12.50", day, "Transport"));
    BudgetController controller(model);
    const auto screen = controller.spendingScreen(
        SpendingPeriod::Month, day, -1, true, SpendingCompare::VsLastPeriod);
    CHECK(screen.spend == "$152.50");
    REQUIRE(screen.expenseSlices.size() == 3);
    CHECK(screen.expenseSlices.at(0).category == "Groceries");
    CHECK(screen.expenseSlices.at(0).amount == "$110.00");
    CHECK(screen.expenseSlices.at(1).category == "Dining out");
    CHECK(screen.expenseSlices.at(1).amount == "$30.00");
    CHECK(screen.expenseSlices.at(2).category == "Transport");
    CHECK(screen.expenseSlices.at(2).amount == "$12.50");
}

TEST_CASE("Spending screen: compare vs. last period names the previous period") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(screen.compare == SpendingCompare::VsLastPeriod);
    CHECK(screen.compareAvailable);
    CHECK_FALSE(screen.notEnoughHistory);
    CHECK(screen.compareNote == QStringLiteral("Compared with November 2026"));
    // December $149.00 against November $130.00.
    CHECK(screen.compareTotal == QStringLiteral("+$19.00 more than November 2026"));
    const SpendingSlice *groceries = sliceNamed(screen, QStringLiteral("Groceries"));
    REQUIRE(groceries);
    CHECK(groceries->change == QStringLiteral("+$22.00 more"));  // $122 against $100
    const SpendingSlice *dining = sliceNamed(screen, QStringLiteral("Dining out"));
    REQUIRE(dining);
    CHECK(dining->change == QStringLiteral("New"));
}

TEST_CASE("Spending screen: compare vs. last period total says less when spending is lower") {
    BudgetModel model;
    spend(model, "100", QDate(2026, 11, 5), "Groceries");
    spend(model, "50", QDate(2026, 12, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(screen.compareTotal == QStringLiteral("$50.00 less than November 2026"));
}

TEST_CASE("Spending screen: compare vs. last period with an empty previous period marks everything New") {
    BudgetModel model;
    spend(model, "50", QDate(2026, 12, 2), "Groceries");
    spend(model, "20", QDate(2026, 12, 3), "Transport");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);
    CHECK_FALSE(screen.notEnoughHistory);
    CHECK(screen.compareNote == QStringLiteral("Compared with November 2026"));
    REQUIRE(screen.slices.size() == 2);
    for (const SpendingSlice &slice : screen.slices) CHECK(slice.change == QStringLiteral("New"));
}

TEST_CASE("Spending screen: compare a selected bar forces this period and turns comparing off") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    for (const SpendingCompare compare :
         {SpendingCompare::Average, SpendingCompare::VsAverage, SpendingCompare::VsLastPeriod}) {
        const SpendingScreen screen =
            controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15), 0, true, compare);
        CHECK(screen.selected == 0);
        CHECK(screen.compare == SpendingCompare::ThisPeriod);
        CHECK_FALSE(screen.compareAvailable);
        for (const SpendingSlice &slice : screen.slices) CHECK(slice.change.isEmpty());
    }
}

TEST_CASE("Spending screen: this period draws each category as its share of the total") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    CHECK(screen.compare == SpendingCompare::ThisPeriod);
    CHECK(screen.compareAvailable);
    CHECK_FALSE(screen.notEnoughHistory);
    REQUIRE(screen.slices.size() == 4);
    CHECK(screen.slices.at(0).category == QStringLiteral("Groceries"));
    CHECK(screen.slices.at(0).fraction == doctest::Approx(122.0 / 149.0));
    CHECK(sliceNamed(screen, QStringLiteral("Transport"))->fraction == doctest::Approx(2.0 / 149.0));
    for (const SpendingSlice &slice : screen.slices) CHECK(slice.change.isEmpty());
}
