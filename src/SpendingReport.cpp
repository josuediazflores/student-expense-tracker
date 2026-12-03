#include "SpendingReport.h"

#include <algorithm>
#include <cmath>

namespace {
const QString kUncategorized = QStringLiteral("Uncategorized");
const QString kBills = QStringLiteral("Bills");

// Qt numbers Monday 1 to Sunday 7; weeks here start on Sunday.
QDate weekStart(const QDate &day) { return day.addDays(-(day.dayOfWeek() % 7)); }

QDate monthStart(const QDate &day) { return QDate(day.year(), day.month(), 1); }

QDate monthEnd(const QDate &day) { return QDate(day.year(), day.month(), day.daysInMonth()); }

QDate quarterStart(const QDate &day) { return QDate(day.year(), (day.month() - 1) / 3 * 3 + 1, 1); }

DecimalCents spendBetween(const QVector<Expense> &expenses, const QDate &start, const QDate &end) {
    DecimalCents total;
    for (const Expense &expense : expenses)
        if (expense.date >= start && expense.date <= end) total = total + expense.amountCents;
    return total;
}

double approximate(const DecimalCents &cents) { return cents.toString().toDouble(); }
}  // namespace

qint64 spreadMonthly(qint64 monthlyCents, const QDate &start, const QDate &end) {
    // The month's running total up to the end of a day, rounded half up. A stretch gets the
    // difference between two running totals, so the weeks of a month add up exactly.
    const auto through = [monthlyCents](qint64 day, qint64 inMonth) {
        return (monthlyCents * day * 2 + inMonth) / (2 * inMonth);
    };
    qint64 total = 0;
    for (QDate from = start; from <= end; from = monthEnd(from).addDays(1)) {
        const QDate to = std::min(monthEnd(from), end);
        const qint64 inMonth = from.daysInMonth();
        total += through(to.day(), inMonth) - through(from.day() - 1, inMonth);
    }
    return total;
}

SpendingReport buildSpendingReport(const BudgetModel &model, PeriodKind kind, const QDate &anchor) {
    SpendingReport report;
    report.kind = kind;
    const auto addStep = [&report](const QDate &start, const QDate &end) {
        report.steps.append({start, end, DecimalCents(), std::nullopt});
    };
    switch (kind) {
    case PeriodKind::Week:
        report.start = weekStart(anchor);
        report.end = report.start.addDays(6);
        for (QDate day = report.start; day <= report.end; day = day.addDays(1)) addStep(day, day);
        break;
    case PeriodKind::Month:
        report.start = monthStart(anchor);
        report.end = monthEnd(anchor);
        for (QDate from = report.start; from <= report.end;) {
            const QDate to = std::min(weekStart(from).addDays(6), report.end);
            addStep(from, to);
            from = to.addDays(1);
        }
        break;
    case PeriodKind::Quarter:
    case PeriodKind::Year:
        report.start = kind == PeriodKind::Year ? QDate(anchor.year(), 1, 1) : quarterStart(anchor);
        report.end = report.start.addMonths(kind == PeriodKind::Year ? 12 : 3).addDays(-1);
        for (QDate month = report.start; month <= report.end; month = month.addMonths(1))
            addStep(month, monthEnd(month));
        break;
    }

    const auto &plan = model.incomePlan();
    const std::optional<qint64> income =
        plan ? plan->monthlyIncomeCents : std::optional<qint64>();
    for (SpendingStep &step : report.steps) {
        step.spend = spendBetween(model.expenses(), step.start, step.end);
        if (income) step.incomeCents = spreadMonthly(*income, step.start, step.end);
    }
    return report;
}

QVector<CategorySpend> spendByCategory(const BudgetModel &model, const QDate &start,
                                       const QDate &end, bool includeBills) {
    QVector<CategorySpend> totals;
    for (const Expense &expense : model.expenses()) {
        if (expense.date < start || expense.date > end) continue;
        const QString name = expense.category.isEmpty() ? kUncategorized : expense.category;
        auto found = std::find_if(totals.begin(), totals.end(),
                                  [&name](const CategorySpend &entry) { return entry.category == name; });
        if (found == totals.end()) totals.append({name, expense.amountCents});
        else found->spend = found->spend + expense.amountCents;
    }
    const auto &plan = model.incomePlan();
    if (includeBills && plan && plan->billsCents() > 0)
        totals.append({kBills, DecimalCents(spreadMonthly(plan->billsCents(), start, end)), true});
    std::stable_sort(totals.begin(), totals.end(), [](const CategorySpend &a, const CategorySpend &b) {
        if (a.spend != b.spend) return a.spend > b.spend;
        return a.category < b.category;
    });
    totals.erase(std::remove_if(totals.begin(), totals.end(),
                                [](const CategorySpend &entry) { return entry.spend == 0; }),
                 totals.end());
    return totals;
}

QVector<int> roundedPercents(const QVector<DecimalCents> &amounts) {
    QVector<double> values;
    double total = 0;
    for (const DecimalCents &amount : amounts) {
        values.append(amount.isNegative() ? 0.0 : approximate(amount));
        total += values.last();
    }
    QVector<int> percents(values.size(), 0);
    if (total <= 0) return percents;
    QVector<QPair<double, int>> remainders;
    int given = 0;
    for (int i = 0; i < values.size(); ++i) {
        const double exact = values.at(i) * 100.0 / total;
        percents[i] = int(std::floor(exact));
        given += percents.at(i);
        remainders.append({exact - percents.at(i), i});
    }
    // Hand the leftover points to the largest remainders; earlier entries win ties.
    std::stable_sort(remainders.begin(), remainders.end(),
                     [](const auto &a, const auto &b) { return a.first > b.first; });
    for (int i = 0; i < 100 - given && i < remainders.size(); ++i) ++percents[remainders.at(i).second];
    return percents;
}

QDate shiftPeriod(PeriodKind kind, const QDate &anchor, int moves) {
    switch (kind) {
    case PeriodKind::Week: return weekStart(anchor).addDays(7LL * moves);
    case PeriodKind::Month: return monthStart(anchor).addMonths(moves);
    case PeriodKind::Quarter: return quarterStart(anchor).addMonths(3 * moves);
    case PeriodKind::Year: return QDate(anchor.year() + moves, 1, 1);
    }
    return anchor;
}
