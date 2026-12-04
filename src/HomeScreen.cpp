// The Home dashboard's numbers, worked out for one day. The View only lays the result out.
#include "BudgetController.h"

#include "BudgetDecisions.h"
#include "BudgetModel.h"
#include "BudgetSummary.h"
#include "ControllerFormat.h"
#include "DecimalCents.h"
#include "SpendingReport.h"

#include <QLocale>

#include <algorithm>
#include <array>

using namespace ControllerFormat;

namespace {
// Upcoming shows a bill due today through this many days later.
constexpr int kUpcomingDays = 13;
constexpr int kRecentCount = 5;
constexpr int kClosestBudgetCount = 3;

QLocale usEnglish() { return QLocale(QLocale::English, QLocale::UnitedStates); }

double dollars(const DecimalCents &cents) { return cents.toDollarsString().toDouble(); }

QString dotted(const QString &heading, const QString &detail) {
    return heading + kHeadingSeparator + detail;
}

// Hidden once the student turned it off, a set-up prompt with no quarter, else the current one.
DiningCard diningCardOf(const BudgetModel &model, const QDate &today) {
    DiningCard card;
    if (model.diningCardHidden()) {
        card.state = DiningCard::State::Hidden;
        return card;
    }
    const std::optional<qsizetype> current = currentDiningQuarter(model.diningQuarters(), today);
    if (!current) return card;
    const DiningQuarter &q = model.diningQuarters().at(*current);
    const DiningPace pace = diningPace(q, model.diningLedger(), today);
    card.state = DiningCard::State::Quarter;
    card.heading = dotted(QStringLiteral("Dining points"), weekdayDate(today));
    card.amount = points(pace.balanceCents);
    if (today < q.start)
        card.line = QStringLiteral("Starts %1").arg(weekdayDate(q.start));
    else if (today > q.end)
        card.line = QStringLiteral("%1 ended %2").arg(q.name, monthDay(q.end));
    else if (today.daysTo(q.end) + 1 < kDaysPerWeek)
        card.line = QStringLiteral("%1 a day until %2").arg(points(pace.safePerDayCents), monthDay(q.end));
    else
        card.line = QStringLiteral("%1 a week until %2")
                        .arg(points(pace.safePerDayCents * kDaysPerWeek), monthDay(q.end));
    card.status = budgetStatusOf(pace.status);
    card.statusText = statusText(card.status);
    card.negative = pace.balanceCents < 0;
    return card;
}

// What the active budgets allow today, and for each day through Saturday.
struct Allowances {
    bool anyActive = false;
    qint64 todayCents = 0;
    qint64 weekCents = 0;
};

Allowances allowancesOf(const BudgetModel &model, const QDate &today, const QDate &saturday) {
    Allowances result;
    for (const Budget &budget : model.budgets()) {
        if (today < budget.startDate || today > budget.endDate) continue;
        const qint64 allowance =
            dailyAllowanceCents(standingOf(budget, model.expenses()), budget, today);
        const qint64 daysInWeek = today.daysTo(std::min(saturday, budget.endDate)) + 1;
        result.anyActive = true;
        result.todayCents += allowance;
        result.weekCents += allowance * daysInWeek;
    }
    return result;
}

// Four Sunday-to-Saturday weeks, the last holding today, each worked out as the Spending page
// does so the two never disagree.
WeeklySpending weeksOf(const BudgetModel &model, const QDate &today) {
    constexpr int count = WeeklySpending::weekCount;
    std::array<DecimalCents, count> totals;
    std::array<SpendingReport, count> reports;
    DecimalCents total;
    for (int index = 0; index < count; ++index) {
        reports[index] = buildSpendingReport(
            model, SpendingPeriod::Week, shiftPeriod(SpendingPeriod::Week, today, index + 1 - count));
        for (const SpendingStep &step : reports[index].steps)
            totals[index] = totals[index] + step.spend;
        total = total + totals[index];
    }

    WeeklySpending weeks;
    weeks.period = shortPeriod(reports.front().start, reports.back().end);
    weeks.total = formatMoney(total);
    weeks.hasSpending = total != 0;

    // Only the grid and bar heights use approximate values. Currency labels stay exact.
    const auto peak = std::max_element(totals.cbegin(), totals.cend());
    const ChartScale scale = chartScale(dollars(*peak), usEnglish());
    weeks.middleTick = scale.middleTick;
    weeks.topTick = scale.topTick;
    for (int index = 0; index < count; ++index) {
        const QDate start = reports[index].start;
        weeks.weeks.at(index) = {
            start.toString(QStringLiteral("MMM d")),
            QStringLiteral("%1 to %2").arg(formatDate(start), formatDate(reports[index].end)),
            formatMoney(totals[index]),
            qMin(1.0, dollars(totals[index]) / scale.top),
            start,
            shortPeriod(start, reports[index].end),
        };
    }
    return weeks;
}

// Running totals in dollars for each day of the month holding `first`, through `lastDay`, plus
// the exact total. Days past `lastDay` are left out.
struct RunningTotals {
    QVector<double> perDay;
    DecimalCents total;
    bool anyExpense = false;
};

RunningTotals runningTotals(const QVector<Expense> &expenses, const QDate &first, int lastDay) {
    QVector<DecimalCents> daily(lastDay);
    RunningTotals result;
    for (const Expense &expense : expenses) {
        if (!countsAsSpending(expense) || expense.date.year() != first.year() ||
            expense.date.month() != first.month() || expense.date.day() > lastDay)
            continue;
        daily[expense.date.day() - 1] = daily[expense.date.day() - 1] + expense.amountCents;
        result.anyExpense = true;
    }
    for (const DecimalCents &day : daily) {
        result.total = result.total + day;
        result.perDay.append(dollars(result.total));
    }
    return result;
}

PaceGraph paceOf(const BudgetModel &model, const QDate &today) {
    const QLocale locale = usEnglish();
    const QDate first(today.year(), today.month(), 1);
    const QDate previous = first.addMonths(-1);
    const QString dayFormat = QStringLiteral("MMM d");

    PaceGraph pace;
    pace.title = locale.toString(first, QStringLiteral("MMMM yyyy"));
    pace.dayCount = first.daysInMonth();
    pace.firstDay = locale.toString(first, dayFormat);
    pace.lastDay = locale.toString(first.addDays(pace.dayCount - 1), dayFormat);

    const RunningTotals spent = runningTotals(model.expenses(), first, today.day());
    pace.spent = spent.perDay;
    pace.spentSoFar = formatMoney(spent.total);
    const RunningTotals last = runningTotals(model.expenses(), previous, previous.daysInMonth());
    if (last.anyExpense) pace.lastMonth = last.perDay;

    // The month's category budgets, else what the monthly money leaves after bills.
    const BudgetMonthSummary month = buildBudgetMonth(model, today.year(), today.month(), today);
    qint64 targetCents = month.assignedCents;
    if (targetCents > 0) {
        pace.targetName = QStringLiteral("%1 budgeted").arg(formatMoney(DecimalCents(targetCents)));
    } else {
        targetCents = month.monthlyMoneyCents ? *month.monthlyMoneyCents - month.billsCents : 0;
        if (targetCents > 0)
            pace.targetName = QStringLiteral("%1 monthly money after bills")
                                  .arg(formatMoney(DecimalCents(targetCents)));
    }
    if (pace.targetName.isEmpty()) targetCents = 0;
    pace.target = targetCents / 100.0;

    if (targetCents > 0) {
        const DecimalCents ideal(roundedShareCents(targetCents, today.day(), pace.dayCount));
        if (spent.total == ideal) {
            pace.paceLine = QStringLiteral("On pace");
        } else if (spent.total < ideal) {
            pace.paceLine = QStringLiteral("%1 under pace").arg(formatMoney(ideal - spent.total));
        } else {
            pace.paceLine = QStringLiteral("%1 over pace").arg(formatMoney(spent.total - ideal));
            pace.overPace = true;
        }
    }

    const double peak = std::max({pace.spent.isEmpty() ? 0.0 : pace.spent.last(),
                                  pace.lastMonth.isEmpty() ? 0.0 : pace.lastMonth.last(),
                                  pace.target});
    const ChartScale scale = chartScale(peak, locale);
    pace.top = scale.top;
    pace.topTick = scale.topTick;
    pace.middleTick = scale.middleTick;
    return pace;
}

// Bills and subscription charges due from today through kUpcomingDays later, soonest first,
// then the bills with no due day.
QVector<UpcomingBillRow> upcomingOf(const BudgetModel &model, const QDate &today) {
    QVector<UpcomingBillRow> dated;
    QVector<UpcomingBillRow> undated;
    // Adds a row due on dueDate when it falls inside the window.
    const auto addDated = [&](UpcomingBillRow row, const QDate &dueDate) {
        row.dueDate = dueDate;
        const qint64 days = today.daysTo(row.dueDate);
        if (days > kUpcomingDays) return;
        row.due = days == 0   ? QStringLiteral("Due today")
                  : days == 1 ? QStringLiteral("Due tomorrow")
                              : QStringLiteral("Due ") +
                                    usEnglish().toString(row.dueDate, QStringLiteral("ddd, MMM d"));
        dated.append(row);
    };
    if (model.incomePlan()) {
        for (const FixedBill &bill : model.incomePlan()->bills) {
            UpcomingBillRow row;
            row.name = bill.name;
            row.amount = formatMoney(DecimalCents(bill.amountCents));
            if (bill.dueDay) {
                addDated(row, nextDueDate(*bill.dueDay, today));
                continue;
            }
            row.due = QStringLiteral("Monthly, no due date set");
            undated.append(row);
        }
    }
    for (const Subscription &s : model.subscriptions()) {
        UpcomingBillRow row;
        row.name = s.name;
        row.amount = formatMoney(DecimalCents(s.amountCents));
        row.subscription = true;
        // A charge still waiting to be posted is due now, so it shows as today.
        addDated(row, std::max(nextSubscriptionCharge(s), today));
    }
    std::stable_sort(dated.begin(), dated.end(), [](const UpcomingBillRow &a, const UpcomingBillRow &b) {
        return a.dueDate < b.dueDate;
    });
    return dated + undated;
}
}  // namespace

HomeScreen BudgetController::homeScreen(const QDate &today) const {
    const QLocale locale = usEnglish();
    HomeScreen home;
    home.today = today;

    // The hero.
    const QString dateLabel = locale.toString(today, QStringLiteral("ddd, MMM d"));
    const QDate weekStart = shiftPeriod(SpendingPeriod::Week, today, 0);
    const QDate saturday = weekStart.addDays(6);
    const Allowances allowances = allowancesOf(model_, today, saturday);
    if (const std::optional<QuarterWeek> week = buildQuarterWeek(model_, today)) {
        home.heroHeading = dotted(QStringLiteral("Left to spend today"), dateLabel);
        home.heroAmount = formatMoney(week->leftTodayCents);
        home.heroNegative = week->leftTodayCents.isNegative();
        home.weekHeading = dotted(QStringLiteral("Left to spend this week"),
                                  shortPeriod(week->weekStart, week->weekEnd));
        home.weekAmount = formatMoney(week->leftThisWeekCents);
    } else if (allowances.anyActive) {
        home.heroHeading = dotted(QStringLiteral("Left to spend today"), dateLabel);
        home.heroAmount = formatMoney(DecimalCents(allowances.todayCents));
        home.weekHeading =
            dotted(QStringLiteral("Left to spend this week"), shortPeriod(weekStart, saturday));
        home.weekAmount = formatMoney(DecimalCents(allowances.weekCents));
    } else {
        const DecimalCents remaining = model_.remainingBudgetCents();
        home.heroHeading = dotted(QStringLiteral("Remaining budget"), dateLabel);
        home.heroAmount = formatMoney(remaining);
        home.heroDetail = QStringLiteral("No active budgets today");
        home.heroNegative = remaining.isNegative();
    }

    home.dining = diningCardOf(model_, today);
    home.weeks = weeksOf(model_, today);
    home.pace = paceOf(model_, today);
    home.upcoming = upcomingOf(model_, today);
    home.upcomingDays = kUpcomingDays + 1;
    home.hasBills = model_.incomePlan() && !model_.incomePlan()->bills.isEmpty();
    home.hasSubscriptions = !model_.subscriptions().isEmpty();

    // Recent: the Transactions page's rows, minus anything dated after today.
    TransactionFilter untilToday;
    untilToday.to = today;
    for (const TransactionMonth &month : transactionsScreen(untilToday).months) {
        for (const TransactionRow &row : month.rows) {
            if (home.recent.size() < kRecentCount) home.recent.append(row);
        }
    }

    // Closest budgets: Over, then Watch, then On track; the fuller one first inside a status.
    home.closestBudgets = budgetMonthScreen(today.year(), today.month(), today).categories;
    std::stable_sort(home.closestBudgets.begin(), home.closestBudgets.end(),
                     [](const BudgetMonthRow &a, const BudgetMonthRow &b) {
                         if (a.status != b.status) return a.status > b.status;
                         return a.spentFraction > b.spentFraction;
                     });
    home.closestBudgets.resize(std::min<qsizetype>(home.closestBudgets.size(), kClosestBudgetCount));
    return home;
}
