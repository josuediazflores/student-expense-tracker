#include "BudgetSummary.h"

#include "DiningPresets.h"
#include "SpendingReport.h"

#include <QString>

#include <algorithm>
#include <limits>

namespace {
// The same rule as the controller's budget matching: a card expense in the budget's category,
// any case, on a day the budget covers.
bool countsToward(const Expense &expense, const Budget &budget) {
    return countsAsSpending(expense) && expense.date >= budget.startDate &&
           expense.date <= budget.endDate &&
           expense.category.compare(budget.category, Qt::CaseInsensitive) == 0;
}

// The share of the days from `first` through `last` that are over once `today` is done:
// 0 before the period starts, 1 once it has ended.
double paceThrough(const QDate &first, const QDate &last, const QDate &today) {
    const qint64 length = first.daysTo(last) + 1;
    const qint64 elapsed = first.daysTo(today) + 1;
    return std::clamp(static_cast<double>(elapsed) / length, 0.0, 1.0);
}

// 85% of an amount of cents, exactly: split at the dollar so the product stays whole.
DecimalCents watchLine(qint64 budgetCents) {
    const qint64 hundredths = budgetCents % 100 * 85;
    const QString text = QStringLiteral("%1.%2")
                             .arg(budgetCents / 100 * 85 + hundredths / 100)
                             .arg(hundredths % 100, 2, 10, QLatin1Char('0'));
    return *DecimalCents::fromDecimal(text);
}

MonthTiming timingOf(int year, int month, const QDate &today) {
    const int key = year * 12 + month;
    const int todayKey = today.year() * 12 + today.month();
    if (key < todayKey) return MonthTiming::Past;
    return key > todayKey ? MonthTiming::Future : MonthTiming::Current;
}

// The Sunday that starts day's week, as the Spending page counts weeks.
QDate sundayOf(const QDate &day) { return shiftPeriod(SpendingPeriod::Week, day, 0); }

// floor(cents * part / whole) for cents >= 0 and 0 <= part <= whole, without overflowing.
qint64 flooredShareCents(qint64 cents, qint64 part, qint64 whole) {
    return cents / whole * part + cents % whole * part / whole;
}

}  // namespace

qint64 wholeCentsOf(const DecimalCents &cents) {
    if (cents.isNegative()) return 0;
    QString text = cents.toString();
    const qsizetype point = text.indexOf(QLatin1Char('.'));
    if (point >= 0) text.truncate(point);
    return text.toLongLong();
}

BudgetQuarter customBudgetQuarter(const QDate &start, const QDate &end) {
    return BudgetQuarter{QStringLiteral("Your dates"), start, end, true};
}

qint64 roundedShareCents(qint64 cents, qint64 part, qint64 whole) {
    const qint64 floored = cents / whole * part;
    const qint64 rest = cents % whole * part;
    return floored + (2 * rest + whole) / (2 * whole);
}

QVector<BudgetQuarter> calendarBudgetQuarters() {
    const QVector<DiningQuarterPreset> &presets = diningQuarterPresets();
    QVector<BudgetQuarter> quarters;
    for (qsizetype i = 0; i < presets.size(); ++i) {
        const QDate end =
            i + 1 < presets.size() ? presets.at(i + 1).start.addDays(-1) : presets.at(i).end;
        quarters.append({presets.at(i).name, presets.at(i).start, end, false});
    }
    return quarters;
}

std::optional<BudgetQuarter> budgetQuarterFor(const BudgetPeriodPlan &plan, const QDate &day) {
    for (const BudgetQuarter &quarter : calendarBudgetQuarters()) {
        if (quarter.start <= day && day <= quarter.end) return quarter;
    }
    if (plan.customStart.isValid() && plan.customStart <= day && day <= plan.customEnd)
        return customBudgetQuarter(plan.customStart, plan.customEnd);
    return std::nullopt;
}

int quarterWeekCount(const BudgetQuarter &quarter) {
    return static_cast<int>(sundayOf(quarter.start).daysTo(sundayOf(quarter.end)) / 7) + 1;
}

qint64 proratedBillsCents(qint64 monthlyCents, const QDate &start, const QDate &end) {
    qint64 total = 0;
    for (QDate month(start.year(), start.month(), 1); month <= end; month = month.addMonths(1)) {
        const QDate first = std::max(month, start);
        const QDate last = std::min(month.addDays(month.daysInMonth() - 1), end);
        const qint64 share =
            roundedShareCents(monthlyCents, first.daysTo(last) + 1, month.daysInMonth());
        // Only bills near the qint64 limit could pass it over 13 months; hold at the limit.
        if (share > std::numeric_limits<qint64>::max() - total)
            return std::numeric_limits<qint64>::max();
        total += share;
    }
    return total;
}

std::optional<QuarterWeek> buildQuarterWeek(const BudgetModel &model, const QDate &today) {
    const BudgetPeriodPlan &plan = model.periodPlan();
    if (plan.kind != BudgetPeriodKind::Quarter || !plan.quarterMoneyCents) return std::nullopt;
    const std::optional<BudgetQuarter> quarter = budgetQuarterFor(plan, today);
    if (!quarter) return std::nullopt;

    QuarterWeek week;
    week.quarter = *quarter;
    week.moneyCents = *plan.quarterMoneyCents;
    if (const std::optional<IncomePlan> &income = model.incomePlan())
        week.billsCents = proratedBillsCents(income->billsCents(), quarter->start, quarter->end);
    const QDate sunday = sundayOf(today);
    week.weekStart = std::max(sunday, quarter->start);
    week.weekEnd = std::min(sunday.addDays(6), quarter->end);
    week.weekNumber = static_cast<int>(sundayOf(quarter->start).daysTo(sunday) / 7) + 1;
    week.weekCount = quarterWeekCount(*quarter);

    DecimalCents spentBeforeWeek;
    DecimalCents spentThisWeek;
    DecimalCents spentThisWeekBeforeToday;
    DecimalCents spentToday;
    for (const Expense &expense : model.expenses()) {
        const QDate &date = expense.date;
        if (!countsAsSpending(expense) || date < quarter->start || date > quarter->end) continue;
        week.spentCents = week.spentCents + expense.amountCents;
        if (date < week.weekStart) spentBeforeWeek = spentBeforeWeek + expense.amountCents;
        if (date < week.weekStart || date > week.weekEnd) continue;
        spentThisWeek = spentThisWeek + expense.amountCents;
        if (date < today) spentThisWeekBeforeToday = spentThisWeekBeforeToday + expense.amountCents;
        if (date == today) spentToday = spentToday + expense.amountCents;
    }

    const DecimalCents afterBills = DecimalCents(week.moneyCents) - DecimalCents(week.billsCents);
    week.leftCents = afterBills - week.spentCents;
    // Money and bills are non-negative and expenses can't be, so this stays within qint64.
    const qint64 remaining = wholeCentsOf(afterBills - spentBeforeWeek);
    week.weekAllowanceCents =
        flooredShareCents(remaining, week.weekStart.daysTo(week.weekEnd) + 1,
                          week.weekStart.daysTo(quarter->end) + 1);
    week.leftThisWeekCents = DecimalCents(week.weekAllowanceCents) - spentThisWeek;
    const qint64 leftBeforeToday =
        wholeCentsOf(DecimalCents(week.weekAllowanceCents) - spentThisWeekBeforeToday);
    week.leftTodayCents =
        DecimalCents(leftBeforeToday / (today.daysTo(week.weekEnd) + 1)) - spentToday;
    return week;
}

BudgetStatus budgetStatus(const DecimalCents &spent, qint64 budgetCents, double paceFraction) {
    if (spent > DecimalCents(budgetCents)) return BudgetStatus::Over;
    if (budgetCents <= 0) return BudgetStatus::OnTrack;
    if (spent >= watchLine(budgetCents)) return BudgetStatus::Watch;
    // Before the period starts there is no pace to be ahead of.
    if (paceFraction <= 0) return BudgetStatus::OnTrack;
    // Only the pace comparison is approximate; the limits above are exact.
    const double spentCents = spent.toString().toDouble();
    return spentCents > budgetCents * paceFraction ? BudgetStatus::Watch : BudgetStatus::OnTrack;
}

BudgetMonthSummary buildBudgetMonth(const BudgetModel &model, int year, int month,
                                    const QDate &today) {
    BudgetMonthSummary summary;
    summary.firstDay = QDate(year, month, 1);
    summary.lastDay = summary.firstDay.addMonths(1).addDays(-1);
    summary.timing = timingOf(year, month, today);
    summary.paceFraction = paceThrough(summary.firstDay, summary.lastDay, today);

    for (const Expense &expense : model.expenses()) {
        if (countsAsSpending(expense) && expense.date >= summary.firstDay &&
            expense.date <= summary.lastDay)
            summary.spentCents = summary.spentCents + expense.amountCents;
    }

    const QVector<Budget> &budgets = model.budgets();
    for (qsizetype i = 0; i < budgets.size(); ++i) {
        const Budget &budget = budgets.at(i);
        if (budget.startDate > summary.lastDay || budget.endDate < summary.firstDay) continue;
        BudgetMonthCategory category;
        category.budgetIndex = i;
        for (const Expense &expense : model.expenses()) {
            if (countsToward(expense, budget)) category.actualCents = category.actualCents + expense.amountCents;
        }
        category.wholeMonth =
            budget.startDate == summary.firstDay && budget.endDate == summary.lastDay;
        category.paceFraction = paceThrough(budget.startDate, budget.endDate, today);
        category.status = budgetStatus(category.actualCents, budget.amountCents, category.paceFraction);
        summary.assignedCents += budget.amountCents;
        summary.categories.append(category);
    }

    summary.remainingCents = DecimalCents(summary.assignedCents) - summary.spentCents;
    summary.status = budgetStatus(summary.spentCents, summary.assignedCents, summary.paceFraction);

    if (const std::optional<IncomePlan> &plan = model.incomePlan()) {
        summary.billsCents = plan->billsCents();
        summary.monthlyMoneyCents = plan->monthlyMoneyCents;
    }
    if (summary.monthlyMoneyCents)
        summary.leftToBudgetCents = DecimalCents(*summary.monthlyMoneyCents) -
                                    DecimalCents(summary.billsCents) -
                                    DecimalCents(summary.assignedCents);
    return summary;
}
