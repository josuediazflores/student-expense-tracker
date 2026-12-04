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

DecimalCents spendBetween(const QVector<Expense> &expenses, const QDate &start, const QDate &end,
                          const std::function<bool(const Expense &)> &include) {
    DecimalCents total;
    for (const Expense &expense : expenses)
        if (expense.date >= start && expense.date <= end && (!include || include(expense)))
            total = total + expense.amountCents;
    return total;
}

DecimalCents magnitude(const DecimalCents &value) {
    return value.isNegative() ? DecimalCents() - value : value;
}

// Adds amount to the entry for category, starting one when it is the first.
void addTo(QVector<CategorySpend> &totals, const CategorySpend &amount) {
    auto found = std::find_if(totals.begin(), totals.end(), [&amount](const CategorySpend &entry) {
        return entry.category == amount.category;
    });
    if (found == totals.end()) totals.append(amount);
    else found->spend = found->spend + amount.spend;
}

// Largest spend first; ties keep the category's name order.
void sortLargestFirst(QVector<CategorySpend> &totals) {
    std::stable_sort(totals.begin(), totals.end(), [](const CategorySpend &a, const CategorySpend &b) {
        if (a.spend != b.spend) return a.spend > b.spend;
        return a.category < b.category;
    });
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

SpendingReport buildSpendingReport(const BudgetModel &model, PeriodKind kind, const QDate &anchor,
                                  const std::function<bool(const Expense &)> &include) {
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
        plan ? plan->monthlyMoneyCents : std::optional<qint64>();
    for (SpendingStep &step : report.steps) {
        step.spend = spendBetween(model.expenses(), step.start, step.end, include);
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
        addTo(totals, {name, expense.amountCents});
    }
    const auto &plan = model.incomePlan();
    if (includeBills && plan && plan->billsCents() > 0)
        totals.append({kBills, DecimalCents(spreadMonthly(plan->billsCents(), start, end)), true});
    sortLargestFirst(totals);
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

DecimalCents averageCents(const DecimalCents &sum, int count) {
    QString text = sum.toString();
    const bool negative = text.startsWith(QLatin1Char('-'));
    if (negative) text.remove(0, 1);
    const qsizetype point = text.indexOf(QLatin1Char('.'));
    // Divide the digits one at a time. The quotient has as many fractional digits as the
    // sum, at least one, and its first one decides the rounding.
    const QString whole = point < 0 ? text : text.left(point);
    QString fraction = point < 0 ? QString() : text.mid(point + 1);
    if (fraction.isEmpty()) fraction = QStringLiteral("0");

    QString quotient;
    qint64 remainder = 0;
    for (const QChar digit : whole + fraction) {
        remainder = remainder * 10 + digit.digitValue();
        quotient.append(QChar::fromLatin1(char('0' + remainder / count)));
        remainder %= count;
    }
    const qsizetype wholeDigits = quotient.size() - fraction.size();
    qint64 cents = quotient.left(wholeDigits).toLongLong();
    if (quotient.at(wholeDigits) >= QLatin1Char('5')) ++cents;
    return DecimalCents(negative ? -cents : cents);
}

SpendingAverage averageSpending(const BudgetModel &model, PeriodKind kind, const QDate &anchor,
                                bool includeBills) {
    constexpr int kMostPeriods = 6;
    SpendingAverage average;
    if (model.expenses().isEmpty()) return average;
    QDate earliest = model.expenses().first().date;
    for (const Expense &expense : model.expenses()) earliest = std::min(earliest, expense.date);

    QVector<CategorySpend> sums;
    DecimalCents totalOfPeriods;
    for (int back = 1; average.periods < kMostPeriods; ++back) {
        const QDate start = shiftPeriod(kind, anchor, -back);
        const QDate end = shiftPeriod(kind, anchor, -back + 1).addDays(-1);
        if (end < earliest) break;  // nothing earlier can have spending
        const QVector<CategorySpend> period = spendByCategory(model, start, end, includeBills);
        const bool hasExpenses = std::any_of(period.begin(), period.end(),
                                             [](const CategorySpend &entry) { return !entry.isBills; });
        if (!hasExpenses) continue;
        ++average.periods;
        for (const CategorySpend &entry : period) {
            addTo(sums, entry);
            totalOfPeriods = totalOfPeriods + entry.spend;
        }
    }
    if (average.periods == 0) return average;

    for (CategorySpend entry : sums) {
        entry.spend = averageCents(entry.spend, average.periods);
        if (entry.spend != 0) average.categories.append(entry);
    }
    // The mean of the periods' totals, not the rows added up: each row's rounding differs.
    average.total = averageCents(totalOfPeriods, average.periods);
    sortLargestFirst(average.categories);
    return average;
}

QVector<CategoryChange> compareSpending(const QVector<CategorySpend> &current,
                                        const QVector<CategorySpend> &other) {
    QVector<CategoryChange> changes;
    const auto find = [&changes](const QString &category) {
        return std::find_if(changes.begin(), changes.end(),
                            [&category](const CategoryChange &change) { return change.category == category; });
    };
    for (const CategorySpend &entry : current) changes.append({entry.category, entry.spend, DecimalCents(), entry.isBills});
    for (const CategorySpend &entry : other) {
        const auto found = find(entry.category);
        if (found == changes.end()) changes.append({entry.category, DecimalCents(), entry.spend, entry.isBills});
        else found->other = entry.spend;
    }
    std::stable_sort(changes.begin(), changes.end(), [](const CategoryChange &a, const CategoryChange &b) {
        const DecimalCents sizeA = magnitude(a.difference());
        const DecimalCents sizeB = magnitude(b.difference());
        if (sizeA != sizeB) return sizeA > sizeB;
        return a.category < b.category;
    });
    return changes;
}
