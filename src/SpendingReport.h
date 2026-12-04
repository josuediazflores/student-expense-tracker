#pragma once

// Where the money went over a period: spend and income for each step of the period, and the
// spend split by category. Plain numbers only (Qt6::Core), so it is tested without the UI.

#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "DecimalCents.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <functional>
#include <optional>

using PeriodKind = SpendingPeriod;

// One bar of the chart: a day (Week), a week inside the month (Month), or a month.
struct SpendingStep {
    QDate start;
    QDate end;  // inclusive
    DecimalCents spend;
    // The plan's monthly money spread evenly over the step's days, to the nearest cent.
    // Empty without monthly money.
    std::optional<qint64> incomeCents;
};

struct CategorySpend {
    QString category;  // "Uncategorized" for an expense saved without one; "Bills" for bills
    DecimalCents spend;
    bool isBills = false;
};

struct SpendingReport {
    PeriodKind kind = PeriodKind::Month;
    QDate start;  // the whole period, inclusive
    QDate end;
    QVector<SpendingStep> steps;  // oldest first
};

// The period of this kind that contains anchor, split into its steps. Weeks run Sunday to
// Saturday; a month's steps are the weeks that touch it, cut at the month's edges.
SpendingReport buildSpendingReport(const BudgetModel &model, PeriodKind kind, const QDate &anchor,
                                   const std::function<bool(const Expense &)> &include = {});

// Expenses dated from start to end (inclusive), added up by category, largest first; ties
// keep the category's name order. With includeBills, the fixed bills spread over those days
// join as one "Bills" entry.
QVector<CategorySpend> spendByCategory(const BudgetModel &model, const QDate &start,
                                       const QDate &end, bool includeBills);

// The monthly amount spread evenly over each day from start to end, to the nearest cent.
// Stretches that together make a whole month add up to exactly the monthly amount.
qint64 spreadMonthly(qint64 monthlyCents, const QDate &start, const QDate &end);

// Whole-number shares of the total that add up to exactly 100 (largest remainder), or all
// zeros when the total is zero. Negative amounts count as zero.
QVector<int> roundedPercents(const QVector<DecimalCents> &amounts);

// The first day of the same kind of period, moves steps earlier (moves < 0) or later.
QDate shiftPeriod(PeriodKind kind, const QDate &anchor, int moves);

// The average of the last six periods of this kind that had spending, walking back from the
// one before anchor's. Each category's sum is divided by periods and rounded to the cent;
// categories that average nothing are left out, the rest are largest first. A period with
// only bills doesn't count. periods == 0 means there isn't any history to average.
struct SpendingAverage {
    int periods = 0;
    QVector<CategorySpend> categories;
    DecimalCents total;
};
SpendingAverage averageSpending(const BudgetModel &model, PeriodKind kind, const QDate &anchor,
                                bool includeBills);

// sum divided by count (count > 0), rounded to a whole cent, halves away from zero. Done in
// decimal digits so the cents stay exact.
DecimalCents averageCents(const DecimalCents &sum, int count);

// One category on both sides of a comparison; a side without the category counts as zero.
struct CategoryChange {
    QString category;
    DecimalCents current;
    DecimalCents other;
    bool isBills = false;
    // Spent now, nothing on the other side.
    bool isNew() const { return other == 0 && current > DecimalCents(); }
    DecimalCents difference() const { return current - other; }
};

// Every category on either side, the biggest change (up or down) first, ties by name.
QVector<CategoryChange> compareSpending(const QVector<CategorySpend> &current,
                                        const QVector<CategorySpend> &other);
