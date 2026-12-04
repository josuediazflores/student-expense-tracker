#include "BudgetSummary.h"

#include <QString>

#include <algorithm>

namespace {
// The same rule as the controller's budget matching: the budget's category, any case, on a
// day the budget covers.
bool countsToward(const Expense &expense, const Budget &budget) {
    return expense.date >= budget.startDate && expense.date <= budget.endDate &&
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
}  // namespace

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
                                    const QDate &today, BudgetSpendScope scope) {
    BudgetMonthSummary summary;
    summary.firstDay = QDate(year, month, 1);
    summary.lastDay = summary.firstDay.addMonths(1).addDays(-1);
    summary.timing = timingOf(year, month, today);
    summary.paceFraction = paceThrough(summary.firstDay, summary.lastDay, today);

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

    for (const Expense &expense : model.expenses()) {
        if (expense.date < summary.firstDay || expense.date > summary.lastDay) continue;
        // One expense counts once in the combined total, even for overlapping saved budgets.
        if (scope == BudgetSpendScope::BudgetedExpenses &&
            std::none_of(summary.categories.cbegin(), summary.categories.cend(),
                         [&](const BudgetMonthCategory &category) {
                             return countsToward(expense, budgets.at(category.budgetIndex));
                         })) continue;
        summary.spentCents = summary.spentCents + expense.amountCents;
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
