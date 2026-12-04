#pragma once

// The numbers behind the Budgets tab for one calendar month. Qt Core only; the controller
// turns them into BudgetMonthScreen text.

#include "BudgetDisplay.h"
#include "BudgetModel.h"

#include <QDate>
#include <QVector>

#include <optional>

// One budget whose dates overlap the month. A budget longer than a month counts in full in
// every month it touches.
struct BudgetMonthCategory {
    qsizetype budgetIndex = -1;  // in BudgetModel::budgets()
    DecimalCents actualCents;    // expenses in its category and inside its dates
    bool wholeMonth = false;     // it runs from the month's first day to its last
    // The share of the budget's days from its start through today, 0 to 1.
    double paceFraction = 0;
    BudgetStatus status = BudgetStatus::OnTrack;
};

enum class MonthTiming { Past, Current, Future };

struct BudgetMonthSummary {
    QDate firstDay;
    QDate lastDay;
    MonthTiming timing = MonthTiming::Current;
    DecimalCents spentCents;        // expenses dated in the month that match the requested scope
    qint64 assignedCents = 0;       // the counted budgets added up
    DecimalCents remainingCents;    // assignedCents - spentCents; may be negative
    double paceFraction = 0;        // the month's days through today, 0 to 1
    BudgetStatus status = BudgetStatus::OnTrack;  // spent against assignedCents
    QVector<BudgetMonthCategory> categories;  // in model order
    qint64 billsCents = 0;                    // the plan's bills, 0 without a plan
    std::optional<qint64> monthlyMoneyCents;  // the plan's amount; empty without one
    // Money - bills - assigned, exact so it cannot overflow; empty without money.
    std::optional<DecimalCents> leftToBudgetCents;
};

// Over: spent past the budget. Watch: at least 85% spent, or more than budget * pace.
// A zero budget with nothing spent is on track.
BudgetStatus budgetStatus(const DecimalCents &spent, qint64 budgetCents, double paceFraction);

BudgetMonthSummary buildBudgetMonth(const BudgetModel &model, int year, int month,
                                    const QDate &today,
                                    BudgetSpendScope scope = BudgetSpendScope::AllExpenses);
