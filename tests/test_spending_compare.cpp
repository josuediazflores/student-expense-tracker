// Clearer spending comparisons, controller side: both periods' names, totals and per-category
// amounts on one common scale, and a totals card whose rows add up. Dates are fixed in 2026.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDecisions.h"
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

void spend(BudgetModel &model, const char *dollars, const QDate &date, const char *category) {
    REQUIRE(model.addExpense(QString::fromLatin1(dollars), date, QString::fromLatin1(category)));
}

const SpendingSlice *sliceNamed(const SpendingScreen &screen, const QString &category) {
    for (const SpendingSlice &slice : screen.slices)
        if (slice.category == category) return &slice;
    return nullptr;
}

QString money(qint64 cents) { return formatMoney(DecimalCents(cents)); }

// Earlier months: October and November 2026. December 2026 is the current period.
// November: Groceries $100, Transport $20, Misc $10 (total $130).
// Averages: Groceries $80, Transport $20, Misc $10 (total $110).
// December: Groceries $122, Transport $2, Dining out $15 (new), Misc $10 (total $149).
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

// Nothing about two periods is shown: no names, no totals, no other-side amounts.
void expectNothingCompared(const SpendingScreen &screen) {
    CHECK(screen.compareCurrentName.isEmpty());
    CHECK(screen.compareOtherName.isEmpty());
    CHECK(screen.compareCurrentTotal.isEmpty());
    CHECK(screen.compareOtherTotal.isEmpty());
    for (const SpendingSlice &slice : screen.slices) {
        CHECK(slice.otherAmount.isEmpty());
        CHECK(slice.otherFraction == 0);
    }
}
}  // namespace

TEST_CASE("Spending compare view: vs. last period names both months and gives each category both amounts") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);

    CHECK(screen.compareCurrentName == QStringLiteral("December 2026"));
    CHECK(screen.compareOtherName == QStringLiteral("November 2026"));
    CHECK(screen.compareCurrentTotal == QStringLiteral("$149.00"));
    CHECK(screen.compareOtherTotal == QStringLiteral("$130.00"));

    // Biggest change first, as before: +$22, -$18, +$15 (New), same.
    REQUIRE(screen.slices.size() == 4);
    CHECK(screen.slices.at(0).category == QStringLiteral("Groceries"));
    CHECK(screen.slices.at(1).category == QStringLiteral("Transport"));
    CHECK(screen.slices.at(2).category == QStringLiteral("Dining out"));
    CHECK(screen.slices.at(3).category == QStringLiteral("Misc"));

    const SpendingSlice *groceries = sliceNamed(screen, QStringLiteral("Groceries"));
    const SpendingSlice *transport = sliceNamed(screen, QStringLiteral("Transport"));
    const SpendingSlice *dining = sliceNamed(screen, QStringLiteral("Dining out"));
    const SpendingSlice *misc = sliceNamed(screen, QStringLiteral("Misc"));
    REQUIRE(groceries);
    REQUIRE(transport);
    REQUIRE(dining);
    REQUIRE(misc);

    CHECK(groceries->amount == QStringLiteral("$122.00"));
    CHECK(groceries->otherAmount == QStringLiteral("$100.00"));
    CHECK(groceries->change == QStringLiteral("+$22.00 more"));
    CHECK(transport->amount == QStringLiteral("$2.00"));
    CHECK(transport->otherAmount == QStringLiteral("$20.00"));
    CHECK(transport->change == QStringLiteral("$18.00 less"));
    CHECK(dining->amount == QStringLiteral("$15.00"));
    CHECK(dining->otherAmount == QStringLiteral("$0.00"));
    CHECK(dining->change == QStringLiteral("New"));
    CHECK(misc->amount == QStringLiteral("$10.00"));
    CHECK(misc->otherAmount == QStringLiteral("$10.00"));
    CHECK(misc->change == QStringLiteral("Same"));

    // One common scale: the largest amount on either side of any row ($122.00) is a full bar.
    CHECK(groceries->fraction == doctest::Approx(1.0));
    CHECK(groceries->otherFraction == doctest::Approx(100.0 / 122.0));
    CHECK(transport->fraction == doctest::Approx(2.0 / 122.0));
    CHECK(transport->otherFraction == doctest::Approx(20.0 / 122.0));
    CHECK(dining->fraction == doctest::Approx(15.0 / 122.0));
    CHECK(dining->otherFraction == doctest::Approx(0.0));
    CHECK(misc->fraction == doctest::Approx(10.0 / 122.0));
    CHECK(misc->otherFraction == doctest::Approx(10.0 / 122.0));
}

TEST_CASE("Spending compare view: the common scale can be set by the other side") {
    // November's $100 is bigger than anything this month, so it is the full-width bar.
    BudgetModel model;
    spend(model, "100", QDate(2026, 11, 5), "Groceries");
    spend(model, "25", QDate(2026, 12, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);
    REQUIRE(screen.slices.size() == 1);
    CHECK(screen.slices.at(0).fraction == doctest::Approx(0.25));
    CHECK(screen.slices.at(0).otherFraction == doctest::Approx(1.0));
}

TEST_CASE("Spending compare view: vs. average calls the other side Average month and shows each category's average") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsAverage);

    CHECK(screen.compareCurrentName == QStringLiteral("December 2026"));
    CHECK(screen.compareOtherName == QStringLiteral("Average month"));
    CHECK(screen.compareCurrentTotal == QStringLiteral("$149.00"));
    CHECK(screen.compareOtherTotal == QStringLiteral("$110.00"));

    const SpendingSlice *groceries = sliceNamed(screen, QStringLiteral("Groceries"));
    const SpendingSlice *transport = sliceNamed(screen, QStringLiteral("Transport"));
    const SpendingSlice *dining = sliceNamed(screen, QStringLiteral("Dining out"));
    const SpendingSlice *misc = sliceNamed(screen, QStringLiteral("Misc"));
    REQUIRE(groceries);
    REQUIRE(transport);
    REQUIRE(dining);
    REQUIRE(misc);
    CHECK(groceries->otherAmount == QStringLiteral("$80.00"));
    CHECK(transport->otherAmount == QStringLiteral("$20.00"));
    CHECK(dining->otherAmount == QStringLiteral("$0.00"));
    CHECK(misc->otherAmount == QStringLiteral("$10.00"));

    CHECK(groceries->fraction == doctest::Approx(1.0));
    CHECK(groceries->otherFraction == doctest::Approx(80.0 / 122.0));
    CHECK(transport->fraction == doctest::Approx(2.0 / 122.0));
    CHECK(transport->otherFraction == doctest::Approx(20.0 / 122.0));
    CHECK(dining->otherFraction == doctest::Approx(0.0));
    CHECK(misc->otherFraction == doctest::Approx(10.0 / 122.0));
}

TEST_CASE("Spending compare view: a week is named by its dates and the average is Average week") {
    BudgetModel model;
    spend(model, "10", QDate(2026, 11, 24), "Groceries");  // the week before
    spend(model, "30", QDate(2026, 11, 17), "Groceries");  // two weeks before
    spend(model, "25", QDate(2026, 12, 2), "Groceries");   // this week
    BudgetController controller(model);

    const SpendingScreen last = controller.spendingScreen(
        SpendingPeriod::Week, QDate(2026, 12, 2), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(last.compareCurrentName == QStringLiteral("Nov 29–Dec 5"));
    CHECK(last.compareOtherName == QStringLiteral("Nov 22–28"));
    CHECK(last.compareCurrentTotal == QStringLiteral("$25.00"));
    CHECK(last.compareOtherTotal == QStringLiteral("$10.00"));

    const SpendingScreen average = controller.spendingScreen(
        SpendingPeriod::Week, QDate(2026, 12, 2), -1, true, SpendingCompare::VsAverage);
    CHECK(average.compareCurrentName == QStringLiteral("Nov 29–Dec 5"));
    CHECK(average.compareOtherName == QStringLiteral("Average week"));
    CHECK(average.compareCurrentTotal == QStringLiteral("$25.00"));
    CHECK(average.compareOtherTotal == QStringLiteral("$20.00"));
}

TEST_CASE("Spending compare view: a quarter is named Q4 2026 against Q3 2026 or Average quarter") {
    BudgetModel model;
    spend(model, "30", QDate(2026, 8, 10), "Groceries");   // Q3
    spend(model, "50", QDate(2026, 5, 10), "Groceries");   // Q2
    spend(model, "45", QDate(2026, 11, 10), "Groceries");  // Q4, the current quarter
    BudgetController controller(model);

    const SpendingScreen last = controller.spendingScreen(
        SpendingPeriod::Quarter, QDate(2026, 11, 10), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(last.compareCurrentName == QStringLiteral("Q4 2026"));
    CHECK(last.compareOtherName == QStringLiteral("Q3 2026"));
    CHECK(last.compareCurrentTotal == QStringLiteral("$45.00"));
    CHECK(last.compareOtherTotal == QStringLiteral("$30.00"));

    const SpendingScreen average = controller.spendingScreen(
        SpendingPeriod::Quarter, QDate(2026, 11, 10), -1, true, SpendingCompare::VsAverage);
    CHECK(average.compareCurrentName == QStringLiteral("Q4 2026"));
    CHECK(average.compareOtherName == QStringLiteral("Average quarter"));
    CHECK(average.compareOtherTotal == QStringLiteral("$40.00"));
}

TEST_CASE("Spending compare view: a year is named 2026 against 2025 or Average year") {
    BudgetModel model;
    spend(model, "60", QDate(2025, 3, 10), "Groceries");
    spend(model, "80", QDate(2024, 3, 10), "Groceries");
    spend(model, "25", QDate(2026, 6, 1), "Groceries");
    BudgetController controller(model);

    const SpendingScreen last = controller.spendingScreen(
        SpendingPeriod::Year, QDate(2026, 6, 15), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(last.compareCurrentName == QStringLiteral("2026"));
    CHECK(last.compareOtherName == QStringLiteral("2025"));
    CHECK(last.compareCurrentTotal == QStringLiteral("$25.00"));
    CHECK(last.compareOtherTotal == QStringLiteral("$60.00"));

    const SpendingScreen average = controller.spendingScreen(
        SpendingPeriod::Year, QDate(2026, 6, 15), -1, true, SpendingCompare::VsAverage);
    CHECK(average.compareCurrentName == QStringLiteral("2026"));
    CHECK(average.compareOtherName == QStringLiteral("Average year"));
    CHECK(average.compareOtherTotal == QStringLiteral("$70.00"));
}

TEST_CASE("Spending compare view: a category only the other side has shows $0.00 now, an empty bar, and less") {
    BudgetModel model;
    spend(model, "20", QDate(2026, 11, 5), "Groceries");
    spend(model, "12.50", QDate(2026, 11, 6), "Transport");
    spend(model, "30", QDate(2026, 12, 5), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);

    const SpendingSlice *transport = sliceNamed(screen, QStringLiteral("Transport"));
    REQUIRE(transport);
    CHECK(transport->amount == QStringLiteral("$0.00"));
    CHECK(transport->otherAmount == QStringLiteral("$12.50"));
    CHECK(transport->fraction == doctest::Approx(0.0));
    CHECK(transport->otherFraction == doctest::Approx(12.5 / 30.0));
    CHECK(transport->change == QStringLiteral("$12.50 less"));
}

TEST_CASE("Spending compare view: an empty previous period still names both sides and shows $0.00 for it") {
    BudgetModel model;
    spend(model, "50", QDate(2026, 12, 2), "Groceries");
    spend(model, "20", QDate(2026, 12, 3), "Transport");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::VsLastPeriod);
    CHECK(screen.compareCurrentName == QStringLiteral("December 2026"));
    CHECK(screen.compareOtherName == QStringLiteral("November 2026"));
    CHECK(screen.compareCurrentTotal == QStringLiteral("$70.00"));
    CHECK(screen.compareOtherTotal == QStringLiteral("$0.00"));
    REQUIRE(screen.slices.size() == 2);
    for (const SpendingSlice &slice : screen.slices) {
        CHECK(slice.otherAmount == QStringLiteral("$0.00"));
        CHECK(slice.otherFraction == doctest::Approx(0.0));
    }
    CHECK(sliceNamed(screen, QStringLiteral("Groceries"))->fraction == doctest::Approx(1.0));
    CHECK(sliceNamed(screen, QStringLiteral("Transport"))->fraction == doctest::Approx(20.0 / 50.0));
}

TEST_CASE("Spending compare view: this period and average modes leave the comparison fields empty") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    const SpendingScreen thisPeriod = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    REQUIRE_FALSE(thisPeriod.slices.isEmpty());
    expectNothingCompared(thisPeriod);

    const SpendingScreen average = controller.spendingScreen(
        SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, SpendingCompare::Average);
    REQUIRE_FALSE(average.slices.isEmpty());
    expectNothingCompared(average);
}

TEST_CASE("Spending compare view: a selected bar turns the comparison fields off") {
    BudgetModel model = twoMonthsThenDecember();
    BudgetController controller(model);
    for (const SpendingCompare compare :
         {SpendingCompare::Average, SpendingCompare::VsAverage, SpendingCompare::VsLastPeriod}) {
        const SpendingScreen screen =
            controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15), 0, true, compare);
        REQUIRE(screen.selected == 0);
        expectNothingCompared(screen);
    }
}

TEST_CASE("Spending compare view: not enough history leaves the comparison fields empty") {
    BudgetModel model;
    spend(model, "50", QDate(2026, 12, 2), "Groceries");  // only the current month
    BudgetController controller(model);
    for (const SpendingCompare compare : {SpendingCompare::Average, SpendingCompare::VsAverage}) {
        const SpendingScreen screen = controller.spendingScreen(
            SpendingPeriod::Month, QDate(2026, 12, 15), -1, true, compare);
        REQUIRE(screen.notEnoughHistory);
        expectNothingCompared(screen);
    }
}

TEST_CASE("Spending compare view: a day with no expenses shows its share of the bills as the total spent") {
    BudgetModel model = withIncome(310000, {{QStringLiteral("Rent"), 155000}});
    BudgetController controller(model);
    // Week of Wed Dec 2 2026 starts on Sun Nov 29; November has 30 days.
    const QDate sunday(2026, 11, 29);
    const qint64 moneyCents = spreadMonthly(310000, sunday, sunday);
    const qint64 billsCents = spreadMonthly(155000, sunday, sunday);
    REQUIRE(billsCents > 0);

    const SpendingScreen day = controller.spendingScreen(SpendingPeriod::Week, QDate(2026, 12, 2), 0, true);
    REQUIRE(day.selected == 0);
    CHECK(day.income == money(moneyCents));
    CHECK(day.spend == QStringLiteral("$0.00"));
    CHECK(day.bills == money(billsCents));
    CHECK(day.totalSpent == day.bills);
    CHECK(day.net == money(moneyCents - billsCents));
}

TEST_CASE("Spending compare view: total spent is expenses plus the bills share and net is money minus it") {
    BudgetModel model = withIncome(310000, {{QStringLiteral("Rent"), 155000}});
    spend(model, "10", QDate(2026, 11, 29), "Groceries");
    BudgetController controller(model);
    const QDate sunday(2026, 11, 29);
    const qint64 moneyCents = spreadMonthly(310000, sunday, sunday);
    const qint64 billsCents = spreadMonthly(155000, sunday, sunday);

    const SpendingScreen day = controller.spendingScreen(SpendingPeriod::Week, QDate(2026, 12, 2), 0, true);
    REQUIRE(day.selected == 0);
    CHECK(day.spend == QStringLiteral("$10.00"));
    CHECK(day.bills == money(billsCents));
    CHECK(day.totalSpent == money(1000 + billsCents));
    CHECK(day.net == money(moneyCents - 1000 - billsCents));
}

TEST_CASE("Spending compare view: a whole month with bills adds up and explains itself") {
    BudgetModel model = withIncome(310000, {{QStringLiteral("Rent"), 62000}});
    spend(model, "40", QDate(2026, 12, 2), "Groceries");
    spend(model, "10", QDate(2026, 12, 8), "Transport");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    CHECK(screen.income == QStringLiteral("$3,100.00"));
    CHECK(screen.spend == QStringLiteral("$50.00"));
    CHECK(screen.bills == QStringLiteral("$620.00"));
    CHECK(screen.totalSpent == QStringLiteral("$670.00"));
    CHECK(screen.net == QStringLiteral("$2,430.00"));
    CHECK(screen.totalsNote ==
          QStringLiteral("Monthly money is your $3,100.00 a month, shared out evenly by day. "
                         "Bills are your fixed bills, shared out the same way. "
                         "Left is monthly money minus expenses and bills."));
}

TEST_CASE("Spending compare view: leaving bills out empties bills and says so in the note") {
    BudgetModel model = withIncome(310000, {{QStringLiteral("Rent"), 62000}});
    spend(model, "40", QDate(2026, 12, 2), "Groceries");
    spend(model, "10", QDate(2026, 12, 8), "Transport");
    BudgetController controller(model);
    const SpendingScreen screen =
        controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15), -1, false);
    CHECK(screen.bills.isEmpty());
    CHECK(screen.spend == QStringLiteral("$50.00"));
    CHECK(screen.totalSpent == screen.spend);
    CHECK(screen.net == QStringLiteral("$3,050.00"));
    CHECK(screen.totalsNote ==
          QStringLiteral("Monthly money is your $3,100.00 a month, shared out evenly by day. "
                         "Bills are left out. "
                         "Left is monthly money minus expenses."));
}

TEST_CASE("Spending compare view: monthly money without bills skips the bills sentence") {
    BudgetModel model = withIncome(310000);
    spend(model, "25", QDate(2026, 12, 2), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    CHECK(screen.bills.isEmpty());
    CHECK(screen.totalSpent == QStringLiteral("$25.00"));
    CHECK(screen.totalsNote ==
          QStringLiteral("Monthly money is your $3,100.00 a month, shared out evenly by day. "
                         "Left is monthly money minus expenses."));
}

TEST_CASE("Spending compare view: no monthly money and no bills means no note and no bills line") {
    BudgetModel model;
    spend(model, "25", QDate(2026, 12, 2), "Groceries");
    BudgetController controller(model);
    const SpendingScreen screen = controller.spendingScreen(SpendingPeriod::Month, QDate(2026, 12, 15));
    CHECK(screen.totalsNote.isEmpty());
    CHECK(screen.bills.isEmpty());
    CHECK(screen.spend == QStringLiteral("$25.00"));
    CHECK(screen.totalSpent == screen.spend);
}
