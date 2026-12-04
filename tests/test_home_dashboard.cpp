// The Home dashboard, controller side: BudgetController::homeScreen(today). Hero, the four
// weeks, the month's pace, Upcoming bills, Recent and the closest budgets, each checked against
// the plan in docs/ship/home-dashboard.md. Every case passes a fixed day, Thursday 2026-12-03,
// so nothing depends on the real calendar. This week is Sunday Nov 29 to Saturday Dec 5.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

namespace {
const QDate kToday(2026, 12, 3);  // a Thursday

// " · " with the real middle dot (U+00B7) and "–" (U+2013), as the screens spell them.
const QString kDot = QString::fromUtf8(" \xC2\xB7 ");
const QString kDash = QString::fromUtf8("\xE2\x80\x93");

QDate d(int year, int month, int day) { return QDate(year, month, day); }

void addBudget(BudgetModel &model, const QString &category, qint64 cents, const QDate &start,
               const QDate &end) {
    QString error;
    REQUIRE_MESSAGE(model.addBudget({category, cents, start, end}, &error), error.toStdString());
}

void addSpend(BudgetModel &model, const QString &amount, const QDate &date,
              const QString &category = QString()) {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(amount, date, category, &error), error.toStdString());
}

void addNamed(BudgetModel &model, const QString &name, const QString &amount, const QDate &date) {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(amount, date, QStringLiteral("Dining out"), {}, name,
                                     QString(), &error),
                    error.toStdString());
}

FixedBill bill(const QString &name, qint64 cents, std::optional<int> dueDay = std::nullopt) {
    FixedBill result;
    result.name = name;
    result.amountCents = cents;
    result.dueDay = dueDay;
    return result;
}

void setPlan(BudgetModel &model, std::optional<qint64> money, QVector<FixedBill> bills = {}) {
    IncomePlan plan;
    plan.monthlyMoneyCents = money;
    plan.bills = bills;
    QString error;
    REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
}

HomeScreen homeOf(BudgetModel &model, const QDate &today = kToday) {
    BudgetController controller(model);
    return controller.homeScreen(today);
}

// The shared setup: Groceries $290.00 for all of December. Today (Dec 3) through Dec 31 is 29
// days, so with nothing spent the allowance is exactly $10.00 a day.
void groceries(BudgetModel &model) {
    addBudget(model, "Groceries", 29000, d(2026, 12, 1), d(2026, 12, 31));
}

const SpendingScreen weekOf(BudgetModel &model, const QDate &day) {
    BudgetController controller(model);
    return controller.spendingScreen(SpendingPeriod::Week, day, -1, false);
}
}  // namespace

// ---- Hero -----------------------------------------------------------------------------

TEST_CASE("hero with active budgets names today and shows the daily allowance") {
    BudgetModel model;
    setPlan(model, 120000, {bill("Rent", 65000)});
    groceries(model);

    const HomeScreen home = homeOf(model);
    CHECK(home.today == kToday);
    CHECK(home.heroHeading == "Left to spend today" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$10.00");
    // The month's "left to budget" line is gone from the card.
    CHECK(home.heroDetail.isEmpty());
    CHECK_FALSE(home.heroNegative);
}

TEST_CASE("hero week line names the Spending page's title for this week") {
    BudgetModel model;
    groceries(model);

    const HomeScreen home = homeOf(model);
    CHECK(home.weekHeading == "Left to spend this week" + kDot + weekOf(model, kToday).title);
    CHECK(home.weekHeading == "Left to spend this week" + kDot + "Nov 29" + kDash + "Dec 5");
}

TEST_CASE("hero without monthly money shows only today's and this week's amounts") {
    BudgetModel model;
    groceries(model);
    addSpend(model, "40", d(2026, 12, 2), "Groceries");

    const HomeScreen home = homeOf(model);
    CHECK(home.heroHeading == "Left to spend today" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$8.62");  // $250.00 over 29 days, rounded down to the cent
    CHECK(home.heroDetail.isEmpty());   // no "remaining across all budgets" line
    CHECK_FALSE(home.weekAmount.isEmpty());
}

TEST_CASE("hero keeps the month line off the card when budgets pass the monthly money") {
    BudgetModel model;
    setPlan(model, 50000, {bill("Rent", 30000)});
    groceries(model);  // $500 - $300 - $290 = -$90, which the card no longer mentions

    const HomeScreen home = homeOf(model);
    CHECK(home.heroDetail.isEmpty());
    const QString texts[] = {home.heroHeading, home.heroAmount, home.heroDetail,
                             home.weekHeading, home.weekAmount};
    for (const QString &text : texts) {
        CHECK_FALSE(text.contains("over your monthly money", Qt::CaseInsensitive));
        CHECK_FALSE(text.contains("left to budget", Qt::CaseInsensitive));
    }
    CHECK_FALSE(home.heroNegative);  // today's allowance itself is not negative
    CHECK(home.heroAmount == "$10.00");
}

TEST_CASE("hero with money but no active budgets falls back to the remaining budget") {
    BudgetModel model;
    setPlan(model, 120000, {bill("Rent", 65000)});
    addBudget(model, "Old", 10000, d(2026, 11, 1), d(2026, 11, 30));  // ended, nothing spent

    const HomeScreen home = homeOf(model);
    CHECK(home.heroHeading == "Remaining budget" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$100.00");  // all budgets minus all spending
    CHECK(home.heroDetail == "No active budgets today");
    CHECK_FALSE(home.heroNegative);
    CHECK(home.weekHeading.isEmpty());
    CHECK(home.weekAmount.isEmpty());
    const QString texts[] = {home.heroHeading, home.heroAmount, home.heroDetail,
                             home.weekHeading, home.weekAmount};
    for (const QString &text : texts)
        CHECK_FALSE(text.contains("left to budget", Qt::CaseInsensitive));
}

TEST_CASE("hero with no active budgets stays at the remaining budget when bills pass the money") {
    BudgetModel model;
    setPlan(model, 10000, {bill("Rent", 15000)});

    const HomeScreen home = homeOf(model);
    CHECK(home.heroHeading == "Remaining budget" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$0.00");
    CHECK_FALSE(home.heroNegative);
    CHECK(home.weekAmount.isEmpty());
    const QString texts[] = {home.heroHeading, home.heroAmount, home.heroDetail,
                             home.weekHeading, home.weekAmount};
    for (const QString &text : texts)
        CHECK_FALSE(text.contains("over your monthly money", Qt::CaseInsensitive));
}

TEST_CASE("hero fallback amount is negative when spending passes every budget") {
    BudgetModel model;
    addBudget(model, "Old", 10000, d(2026, 11, 1), d(2026, 11, 30));
    addSpend(model, "130", d(2026, 11, 5), "Old");  // $30.00 over

    const HomeScreen home = homeOf(model);
    CHECK(home.heroHeading == "Remaining budget" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "-$30.00");
    CHECK(home.heroNegative);
    CHECK(home.heroDetail == "No active budgets today");
}

TEST_CASE("hero with neither budgets nor money shows the remaining budget") {
    BudgetModel model;
    addBudget(model, "Old", 10000, d(2026, 11, 1), d(2026, 11, 30));
    addSpend(model, "30", d(2026, 11, 5), "Old");

    const HomeScreen home = homeOf(model);
    CHECK(home.heroHeading == "Remaining budget" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$70.00");
    CHECK(home.heroDetail == "No active budgets today");
    CHECK(home.weekHeading.isEmpty());
    CHECK(home.weekAmount.isEmpty());
}

// ---- Week amount ----------------------------------------------------------------------

TEST_CASE("week amount is the daily allowance times the days left through Saturday") {
    BudgetModel model;
    groceries(model);

    // Thu, Fri and Sat: 3 days at $10.00.
    CHECK(homeOf(model).weekAmount == "$30.00");
}

TEST_CASE("week amount counts only a budget's own days when it ends before Saturday") {
    BudgetModel model;
    groceries(model);
    addBudget(model, "Transport", 3000, d(2026, 12, 1), d(2026, 12, 4));  // Dec 3-4: 2 days

    const HomeScreen home = homeOf(model);
    CHECK(home.heroAmount == "$25.00");   // $10.00 + $15.00 today
    CHECK(home.weekAmount == "$60.00");   // $10.00 x 3 days + $15.00 x 2 days
}

TEST_CASE("week amount counts a budget that ends today for one day") {
    BudgetModel model;
    addBudget(model, "Today", 1000, d(2026, 12, 1), d(2026, 12, 3));

    const HomeScreen home = homeOf(model);
    CHECK(home.heroAmount == "$10.00");
    CHECK(home.weekAmount == "$10.00");
}

TEST_CASE("week amount: an over budget adds $0") {
    BudgetModel model;
    groceries(model);
    addBudget(model, "Dining", 2000, d(2026, 12, 1), d(2026, 12, 31));
    addSpend(model, "25", d(2026, 12, 2), "Dining");  // $5.00 over

    const HomeScreen home = homeOf(model);
    CHECK(home.heroAmount == "$10.00");
    CHECK(home.weekAmount == "$30.00");
}

TEST_CASE("week amount multiplies the allowance in whole cents") {
    BudgetModel model;
    addBudget(model, "Books", 10000, d(2026, 12, 3), d(2026, 12, 31));

    const HomeScreen home = homeOf(model);
    CHECK(home.heroAmount == "$3.44");     // 10000 / 29 = 344.8 cents, rounded down
    CHECK(home.weekAmount == "$10.32");    // 344 x 3, not 10.34
}

TEST_CASE("week amount leaves out budgets that have not started or have ended") {
    BudgetModel model;
    groceries(model);
    addBudget(model, "Later", 5000, d(2026, 12, 10), d(2026, 12, 31));
    addBudget(model, "Earlier", 5000, d(2026, 11, 1), d(2026, 12, 2));

    const HomeScreen home = homeOf(model);
    CHECK(home.heroAmount == "$10.00");
    CHECK(home.weekAmount == "$30.00");
}

TEST_CASE("week amount on a Saturday counts one day and on a Sunday seven") {
    BudgetModel model;
    groceries(model);

    const HomeScreen saturday = homeOf(model, d(2026, 12, 5));
    CHECK(saturday.heroAmount == "$10.74");  // 29000 / 27 days left
    CHECK(saturday.weekAmount == "$10.74");

    const HomeScreen sunday = homeOf(model, d(2026, 12, 6));
    CHECK(sunday.heroAmount == "$11.15");  // 29000 / 26 days left
    CHECK(sunday.weekAmount == "$78.05");  // 1115 x 7 days, Dec 6 through Dec 12
    CHECK(sunday.weekHeading ==
          "Left to spend this week" + kDot + weekOf(model, d(2026, 12, 6)).title);
}

// ---- Weeks ----------------------------------------------------------------------------

namespace {
// Expenses over the four weeks, and two that fall outside them.
void fourWeeksOfSpending(BudgetModel &model) {
    addSpend(model, "10.00", d(2026, 11, 9));    // week of Nov 8
    addSpend(model, "86.40", d(2026, 11, 18));   // week of Nov 15
    addSpend(model, "5.00", d(2026, 11, 22));    // week of Nov 22 (its Sunday)
    addSpend(model, "7.00", d(2026, 11, 28));    // week of Nov 22 (its Saturday)
    addSpend(model, "20.00", d(2026, 11, 29));   // this week's Sunday
    addSpend(model, "1.25", d(2026, 12, 3));     // today
    addSpend(model, "75.00", d(2026, 12, 5));    // later this week: still this week's bar
    addSpend(model, "999.00", d(2026, 12, 6));   // next week: in no bar
    addSpend(model, "300.00", d(2026, 11, 7));   // the Saturday before the first week
}
}  // namespace

TEST_CASE("weeks are four Sunday starts and the last one holds today") {
    BudgetModel model;
    fourWeeksOfSpending(model);

    const HomeScreen home = homeOf(model);
    const QDate starts[] = {d(2026, 11, 8), d(2026, 11, 15), d(2026, 11, 22), d(2026, 11, 29)};
    for (int i = 0; i < WeeklySpending::weekCount; ++i) {
        CAPTURE(i);
        CHECK(home.weeks.weeks[i].start == starts[i]);
        CHECK(home.weeks.weeks[i].start.dayOfWeek() == 7);  // Sunday
    }
    const QDate last = home.weeks.weeks[WeeklySpending::weekCount - 1].start;
    CHECK(last <= kToday);
    CHECK(kToday <= last.addDays(6));
    CHECK(home.weeks.period.startsWith("Nov 8"));
    CHECK(home.weeks.period.endsWith("Dec 5"));
}

TEST_CASE("weeks match Spending: each bar's amount and title are the Spending week's") {
    BudgetModel model;
    setPlan(model, 120000, {bill("Rent", 65000)});  // bills must stay out of the bars
    fourWeeksOfSpending(model);

    const HomeScreen home = homeOf(model);
    for (const WeeklySpendingBar &bar : home.weeks.weeks) {
        CAPTURE(bar.start.toString(Qt::ISODate));
        const SpendingScreen spending = weekOf(model, bar.start);
        CHECK(bar.amount == spending.spend);
        CHECK(bar.title == spending.title);
    }
    // The title is the Spending page's: "Nov 29–Dec 5" for this week.
    CHECK(home.weeks.weeks[3].title == "Nov 29" + kDash + "Dec 5");
}

TEST_CASE("weeks match Spending: a future-dated expense later this week counts in this week") {
    BudgetModel model;
    fourWeeksOfSpending(model);

    const HomeScreen home = homeOf(model);
    CHECK(home.weeks.weeks[0].amount == "$10.00");
    CHECK(home.weeks.weeks[1].amount == "$86.40");
    CHECK(home.weeks.weeks[2].amount == "$12.00");
    CHECK(home.weeks.weeks[3].amount == "$96.25");  // $20.00 + $1.25 + $75.00 on Dec 5
}

TEST_CASE("weeks keep the chart's labels, ticks and bar heights") {
    BudgetModel model;
    fourWeeksOfSpending(model);

    const HomeScreen home = homeOf(model);
    CHECK(home.weeks.hasSpending);
    CHECK(home.weeks.total == "$204.65");
    CHECK(home.weeks.topTick == "$100");
    CHECK(home.weeks.middleTick == "$50");
    CHECK(home.weeks.weeks[0].startLabel == "Nov 8");
    CHECK(home.weeks.weeks[3].startLabel == "Nov 29");
    CHECK(home.weeks.weeks[0].fraction == doctest::Approx(0.10));
    CHECK(home.weeks.weeks[1].fraction == doctest::Approx(0.864));
    CHECK(home.weeks.weeks[3].fraction == doctest::Approx(0.9625));
}

TEST_CASE("weeks are empty when no expense falls inside them") {
    BudgetModel model;
    addSpend(model, "100", d(2026, 10, 1));

    const HomeScreen home = homeOf(model);
    CHECK_FALSE(home.weeks.hasSpending);
    CHECK(home.weeks.total == "$0.00");
    for (const WeeklySpendingBar &bar : home.weeks.weeks) {
        CHECK(bar.amount == "$0.00");
        CHECK(bar.fraction == 0);
    }
}

// ---- Pace -----------------------------------------------------------------------------

TEST_CASE("pace runs a total for each day through today and ignores later days") {
    BudgetModel model;
    groceries(model);
    addSpend(model, "100", d(2026, 12, 1), "Groceries");
    addSpend(model, "200", d(2026, 12, 2), "Groceries");
    addSpend(model, "112.30", d(2026, 12, 3), "Groceries");
    addSpend(model, "50", d(2026, 12, 20), "Groceries");  // later: not in the line

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.title == "December 2026");
    CHECK(pace.dayCount == 31);
    REQUIRE(pace.spent.size() == kToday.day());
    CHECK(pace.spent[0] == doctest::Approx(100.0));
    CHECK(pace.spent[1] == doctest::Approx(300.0));
    CHECK(pace.spent[2] == doctest::Approx(412.30));
    CHECK(pace.spentSoFar == "$412.30");
    CHECK(pace.firstDay == "Dec 1");
    CHECK(pace.lastDay == "Dec 31");
}

TEST_CASE("pace target is the month's budgets added up, and over pace says so") {
    BudgetModel model;
    addBudget(model, "Groceries", 50000, d(2026, 12, 1), d(2026, 12, 31));
    addSpend(model, "100", d(2026, 12, 1), "Groceries");
    addSpend(model, "200", d(2026, 12, 2), "Groceries");
    addSpend(model, "112.30", d(2026, 12, 3), "Groceries");
    addSpend(model, "20", d(2026, 11, 15));  // last month, so the comparison line exists

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.target == doctest::Approx(500.0));
    CHECK(pace.targetName == "$500.00 budgeted");
    // The ideal by day 3 is round(50000 x 3 / 31) = 4839 cents, $48.39.
    CHECK(pace.paceLine == "$363.91 over pace");
    CHECK(pace.overPace);
    // The shared chart scale over the largest of $412.30, last month and $500.
    CHECK(pace.top == doctest::Approx(500.0));
    CHECK(pace.topTick == "$500");
    CHECK(pace.middleTick == "$250");
}

TEST_CASE("pace under the ideal says how far under") {
    BudgetModel model;
    addBudget(model, "Groceries", 50000, d(2026, 12, 1), d(2026, 12, 31));
    addSpend(model, "40", d(2026, 12, 2), "Groceries");

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.spentSoFar == "$40.00");
    CHECK(pace.paceLine == "$8.39 under pace");  // $48.39 ideal
    CHECK_FALSE(pace.overPace);
}

TEST_CASE("pace exactly on the ideal says On pace") {
    BudgetModel model;
    addBudget(model, "Groceries", 31000, d(2026, 12, 1), d(2026, 12, 31));  // $10.00 a day
    addSpend(model, "30", d(2026, 12, 1), "Groceries");

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.paceLine == "On pace");
    CHECK_FALSE(pace.overPace);
}

TEST_CASE("pace without budgets aims at the monthly money after bills") {
    BudgetModel model;
    setPlan(model, 120000, {bill("Rent", 65000)});
    addSpend(model, "20", d(2026, 12, 1));

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.target == doctest::Approx(550.0));
    CHECK(pace.targetName == "$550.00 monthly money after bills");
    // The ideal by day 3 is round(55000 x 3 / 31) = 5323 cents, $53.23.
    CHECK(pace.paceLine == "$33.23 under pace");
    CHECK_FALSE(pace.overPace);
}

TEST_CASE("pace prefers the month's budgets over the monthly money") {
    BudgetModel model;
    setPlan(model, 120000, {bill("Rent", 65000)});
    addBudget(model, "Groceries", 50000, d(2026, 12, 1), d(2026, 12, 31));

    const PaceGraph pace = homeOf(model).pace;
    CHECK(pace.target == doctest::Approx(500.0));
    CHECK(pace.targetName == "$500.00 budgeted");
}

TEST_CASE("pace has no target without budgets this month or money left after bills") {
    BudgetModel noPlan;
    addBudget(noPlan, "Old", 10000, d(2026, 11, 1), d(2026, 11, 30));
    addSpend(noPlan, "20", d(2026, 12, 1));

    BudgetModel billsTooBig;
    setPlan(billsTooBig, 50000, {bill("Rent", 65000)});

    for (BudgetModel *model : {&noPlan, &billsTooBig}) {
        const PaceGraph pace = homeOf(*model).pace;
        CHECK(pace.target == 0);
        CHECK(pace.targetName.isEmpty());
        CHECK(pace.paceLine.isEmpty());
        CHECK_FALSE(pace.overPace);
        CHECK(pace.spent.size() == kToday.day());
    }
}

TEST_CASE("pace last month is a running total for every day, and empty without spending") {
    BudgetModel model;
    addSpend(model, "30", d(2026, 11, 2));
    addSpend(model, "20", d(2026, 11, 15));

    const PaceGraph pace = homeOf(model).pace;
    REQUIRE(pace.lastMonth.size() == 30);  // all of November
    CHECK(pace.lastMonth[0] == doctest::Approx(0.0));
    CHECK(pace.lastMonth[1] == doctest::Approx(30.0));
    CHECK(pace.lastMonth[13] == doctest::Approx(30.0));
    CHECK(pace.lastMonth[14] == doctest::Approx(50.0));
    CHECK(pace.lastMonth[29] == doctest::Approx(50.0));

    BudgetModel earlier;
    addSpend(earlier, "30", d(2026, 10, 2));  // two months back: last month had none
    CHECK(homeOf(earlier).pace.lastMonth.isEmpty());

    // In January, last month is December of the year before.
    BudgetModel january;
    addSpend(january, "10", d(2026, 12, 31));
    const PaceGraph newYear = homeOf(january, d(2027, 1, 5)).pace;
    CHECK(newYear.title == "January 2027");
    CHECK(newYear.dayCount == 31);
    REQUIRE(newYear.lastMonth.size() == 31);
    CHECK(newYear.lastMonth[30] == doctest::Approx(10.0));
    CHECK(newYear.spent.size() == 5);
}

// ---- Upcoming -------------------------------------------------------------------------

TEST_CASE("upcoming window shows bills due today through 13 days ahead, soonest first") {
    BudgetModel model;
    setPlan(model, 300000,
            {bill("Rent", 65000, 5), bill("Phone", 4550, 3), bill("Gym", 3000, 4),
             bill("Netflix", 1599), bill("Insurance", 12000, 5), bill("Spotify", 1099),
             bill("Car", 20000, 23)});

    const HomeScreen home = homeOf(model);
    REQUIRE(home.upcoming.size() == 6);  // Car is due Dec 23, 20 days away
    CHECK(home.hasBills);

    CHECK(home.upcoming[0].name == "Phone");
    CHECK(home.upcoming[0].amount == "$45.50");
    CHECK(home.upcoming[0].due == "Due today");
    CHECK(home.upcoming[0].dueDate == d(2026, 12, 3));

    CHECK(home.upcoming[1].name == "Gym");
    CHECK(home.upcoming[1].due == "Due tomorrow");
    CHECK(home.upcoming[1].dueDate == d(2026, 12, 4));

    CHECK(home.upcoming[2].name == "Rent");  // same day: entry order, Rent before Insurance
    CHECK(home.upcoming[2].amount == "$650.00");
    CHECK(home.upcoming[2].due == "Due Sat, Dec 5");
    CHECK(home.upcoming[2].dueDate == d(2026, 12, 5));
    CHECK(home.upcoming[3].name == "Insurance");
    CHECK(home.upcoming[3].due == "Due Sat, Dec 5");

    // Bills with no due day follow, in entry order.
    CHECK(home.upcoming[4].name == "Netflix");
    CHECK(home.upcoming[4].due == "Monthly, no due date set");
    CHECK_FALSE(home.upcoming[4].dueDate.isValid());
    CHECK(home.upcoming[5].name == "Spotify");
    CHECK(home.upcoming[5].due == "Monthly, no due date set");
    CHECK_FALSE(home.upcoming[5].dueDate.isValid());
}

TEST_CASE("upcoming window ends 13 days from today, counting both ends") {
    BudgetModel model;
    setPlan(model, std::nullopt, {bill("Last day", 1000, 16), bill("Too late", 2000, 17)});

    const HomeScreen home = homeOf(model);
    REQUIRE(home.upcoming.size() == 1);
    CHECK(home.upcoming[0].name == "Last day");
    CHECK(home.upcoming[0].due == "Due Wed, Dec 16");
    CHECK(home.hasBills);
}

TEST_CASE("upcoming window: a due day that passed rolls to next month and drops out of range") {
    BudgetModel model;
    setPlan(model, std::nullopt, {bill("Early", 1000, 1), bill("Yesterday", 2000, 2)});

    const HomeScreen home = homeOf(model);  // Jan 1 and Jan 2 are 29 and 30 days away
    CHECK(home.upcoming.isEmpty());
    CHECK(home.hasBills);
}

TEST_CASE("upcoming window follows the month end into next month") {
    BudgetModel model;
    setPlan(model, std::nullopt, {bill("Rent", 65000, 2), bill("Phone", 4550, 31)});

    const HomeScreen home = homeOf(model, d(2026, 12, 28));  // a Monday
    REQUIRE(home.upcoming.size() == 2);
    CHECK(home.upcoming[0].name == "Phone");
    CHECK(home.upcoming[0].due == "Due Thu, Dec 31");
    CHECK(home.upcoming[1].name == "Rent");
    CHECK(home.upcoming[1].due == "Due Sat, Jan 2");
    CHECK(home.upcoming[1].dueDate == d(2027, 1, 2));
}

TEST_CASE("upcoming window is empty without bills, and hasBills says whether any are saved") {
    BudgetModel none;
    HomeScreen home = homeOf(none);
    CHECK(home.upcoming.isEmpty());
    CHECK_FALSE(home.hasBills);

    BudgetModel moneyOnly;
    setPlan(moneyOnly, 120000);
    home = homeOf(moneyOnly);
    CHECK(home.upcoming.isEmpty());
    CHECK_FALSE(home.hasBills);
}

// ---- Recent ---------------------------------------------------------------------------

TEST_CASE("recent skips future: newest first, at most five, none after today") {
    BudgetModel model;
    addNamed(model, "Pizza", "15", d(2026, 12, 2));
    addNamed(model, "Trip", "500", d(2027, 12, 3));   // a year ahead
    addNamed(model, "Coffee", "4.50", d(2026, 11, 27));
    addNamed(model, "Movie", "14", d(2026, 12, 4));    // tomorrow
    addNamed(model, "Gas", "30", d(2026, 12, 3));      // today counts
    addNamed(model, "Lunch", "12", d(2026, 11, 28));
    addNamed(model, "Tea", "3", d(2026, 11, 20));
    addNamed(model, "Books", "80", d(2026, 12, 1));
    addNamed(model, "Bus", "2.75", d(2026, 11, 30));

    BudgetController controller(model);
    const HomeScreen home = controller.homeScreen(kToday);

    REQUIRE(home.recent.size() == 5);
    const QStringList expected{"Gas", "Pizza", "Books", "Bus", "Lunch"};
    for (int i = 0; i < expected.size(); ++i) {
        CAPTURE(i);
        CHECK(home.recent[i].title == expected[i]);
        CHECK(home.recent[i].dateValue <= kToday);
    }
    CHECK(home.recent[0].amount == "$30.00");
}

TEST_CASE("recent skips future: its rows are the Transactions page's rows") {
    BudgetModel model;
    addNamed(model, "Movie", "14", d(2026, 12, 4));  // tomorrow: skipped
    addNamed(model, "Pizza", "15", d(2026, 12, 2));
    addNamed(model, "Gas", "30", d(2026, 12, 3));
    addNamed(model, "Gas again", "31", d(2026, 12, 3));  // same day as Gas

    BudgetController controller(model);
    const HomeScreen home = controller.homeScreen(kToday);

    QVector<TransactionRow> expected;
    for (const TransactionMonth &month : controller.transactionsScreen().months)
        for (const TransactionRow &row : month.rows)
            if (row.dateValue <= kToday) expected.append(row);

    REQUIRE(home.recent.size() == 3);
    REQUIRE(expected.size() == 3);
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        CHECK(home.recent[i].shownRow == expected[i].shownRow);
        CHECK(home.recent[i].title == expected[i].title);
        CHECK(home.recent[i].category == expected[i].category);
        CHECK(home.recent[i].date == expected[i].date);
        CHECK(home.recent[i].amount == expected[i].amount);
    }
    // The shown row is the row expenseForm and the other expense actions take.
    const auto form = controller.expenseForm(home.recent[1].shownRow);
    REQUIRE(form.has_value());
    CHECK(form->name == home.recent[1].name);
}

TEST_CASE("recent is empty when every expense is dated after today") {
    BudgetModel model;
    addNamed(model, "Movie", "14", d(2026, 12, 4));
    addNamed(model, "Trip", "500", d(2027, 12, 3));

    CHECK(homeOf(model).recent.isEmpty());
}

// ---- Closest budgets ------------------------------------------------------------------

TEST_CASE("closest budgets are at most three, Over first, then Watch by how full they are") {
    BudgetModel model;
    for (const char *name : {"Fun", "Books", "Misc"})
        addBudget(model, name, 100000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Food", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Travel", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Gym", 10000, d(2026, 12, 1), d(2026, 12, 31));
    addBudget(model, "Old", 10000, d(2026, 11, 1), d(2026, 11, 30));  // not this month's
    addSpend(model, "20", d(2026, 12, 2), "Fun");
    addSpend(model, "50", d(2026, 12, 2), "Books");
    addSpend(model, "50", d(2026, 12, 2), "Misc");
    addSpend(model, "90", d(2026, 12, 2), "Food");    // 90%: Watch
    addSpend(model, "120", d(2026, 12, 2), "Travel");  // Over
    addSpend(model, "95", d(2026, 12, 2), "Gym");      // 95%: Watch
    addSpend(model, "500", d(2026, 11, 5), "Old");

    const HomeScreen home = homeOf(model);
    REQUIRE(home.closestBudgets.size() == 3);
    CHECK(home.closestBudgets[0].category == "Travel");
    CHECK(home.closestBudgets[0].status == BudgetStatus::Over);
    CHECK(home.closestBudgets[1].category == "Gym");
    CHECK(home.closestBudgets[1].status == BudgetStatus::Watch);
    CHECK(home.closestBudgets[2].category == "Food");
    CHECK(home.closestBudgets[2].status == BudgetStatus::Watch);
}

TEST_CASE("closest budgets within On track put the larger share first and keep ties in order") {
    BudgetModel model;
    for (const char *name : {"Fun", "Books", "Misc"})
        addBudget(model, name, 100000, d(2026, 12, 1), d(2026, 12, 31));
    addSpend(model, "20", d(2026, 12, 2), "Fun");    // 2%
    addSpend(model, "50", d(2026, 12, 2), "Books");  // 5%
    addSpend(model, "50", d(2026, 12, 2), "Misc");   // 5%, added after Books

    const HomeScreen home = homeOf(model);
    REQUIRE(home.closestBudgets.size() == 3);
    CHECK(home.closestBudgets[0].category == "Books");
    CHECK(home.closestBudgets[1].category == "Misc");
    CHECK(home.closestBudgets[2].category == "Fun");
    for (const BudgetMonthRow &row : home.closestBudgets) CHECK(row.status == BudgetStatus::OnTrack);
}

TEST_CASE("closest budgets rank by status before share: a Watch ahead of pace beats a fuller On track") {
    BudgetModel model;
    addBudget(model, "Slow", 100000, d(2026, 12, 1), d(2026, 12, 10));  // pace 3/10
    addBudget(model, "Fast", 100000, d(2026, 12, 1), d(2026, 12, 31));  // pace 3/31
    addSpend(model, "250", d(2026, 12, 2), "Slow");  // 25%, under its pace: On track
    addSpend(model, "150", d(2026, 12, 2), "Fast");  // 15%, ahead of its pace: Watch

    const HomeScreen home = homeOf(model);
    REQUIRE(home.closestBudgets.size() == 2);
    REQUIRE(home.closestBudgets[0].category == "Fast");
    REQUIRE(home.closestBudgets[1].category == "Slow");
    CHECK(home.closestBudgets[0].status == BudgetStatus::Watch);
    CHECK(home.closestBudgets[1].status == BudgetStatus::OnTrack);
    CHECK(home.closestBudgets[0].spentFraction < home.closestBudgets[1].spentFraction);
}

// ---- Nothing saved --------------------------------------------------------------------

TEST_CASE("empty: no budgets, money, bills or expenses gives an honest, empty Home") {
    BudgetModel model;
    const HomeScreen home = homeOf(model);

    CHECK(home.today == kToday);
    CHECK(home.heroHeading == "Remaining budget" + kDot + "Thu, Dec 3");
    CHECK(home.heroAmount == "$0.00");
    CHECK(home.heroDetail == "No active budgets today");
    CHECK_FALSE(home.heroNegative);
    CHECK(home.weekHeading.isEmpty());
    CHECK(home.weekAmount.isEmpty());

    CHECK_FALSE(home.weeks.hasSpending);
    CHECK(home.weeks.total == "$0.00");
    for (const WeeklySpendingBar &bar : home.weeks.weeks) {
        CHECK(bar.amount == "$0.00");
        CHECK(bar.fraction == 0);
    }

    CHECK(home.pace.title == "December 2026");
    CHECK(home.pace.dayCount == 31);
    REQUIRE(home.pace.spent.size() == 3);
    for (double value : home.pace.spent) CHECK(value == 0);
    CHECK(home.pace.lastMonth.isEmpty());
    CHECK(home.pace.target == 0);
    CHECK(home.pace.targetName.isEmpty());
    CHECK(home.pace.paceLine.isEmpty());
    CHECK_FALSE(home.pace.overPace);
    CHECK(home.pace.spentSoFar == "$0.00");

    CHECK(home.upcoming.isEmpty());
    CHECK_FALSE(home.hasBills);
    CHECK(home.recent.isEmpty());
    CHECK(home.closestBudgets.isEmpty());
}
