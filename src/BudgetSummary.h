#pragma once

// The numbers behind the Budgets tab for one calendar month, and for the budget quarter in
// quarter mode. Qt Core only; the controller turns them into BudgetMonthScreen text.

#include "BudgetDisplay.h"
#include "BudgetModel.h"

#include <QDate>
#include <QString>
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
    DecimalCents spentCents;        // every expense dated in the month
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
                                    const QDate &today);

// round(cents * part / whole), halves up, without overflowing for any cents >= 0 and
// 0 <= part <= whole.
qint64 roundedShareCents(qint64 cents, qint64 part, qint64 whole);

// One budget quarter: a preset's first day of classes through the day before the next preset
// starts, so a break belongs to the quarter before it; or the student's own dates.
struct BudgetQuarter {
    QString name;
    QDate start, end;
    bool custom = false;
};
// From diningQuarterPresets(), in date order. The last one ends on its own last day of finals.
QVector<BudgetQuarter> calendarBudgetQuarters();
// The whole cents of a non-negative amount, rounded down; 0 for a negative one.
qint64 wholeCentsOf(const DecimalCents &cents);
// The student's own dates as a budget quarter, named "Your dates".
BudgetQuarter customBudgetQuarter(const QDate &start, const QDate &end);
// The calendar budget quarter holding day; else the plan's custom dates, named "Your dates",
// when they hold it; else empty.
std::optional<BudgetQuarter> budgetQuarterFor(const BudgetPeriodPlan &plan, const QDate &day);
// The Sunday-to-Saturday weeks the quarter touches, a short first or last week included.
int quarterWeekCount(const BudgetQuarter &quarter);
// The monthly bills over start..end: each calendar month's share by days, rounded half up to
// the cent, then added.
qint64 proratedBillsCents(qint64 monthlyCents, const QDate &start, const QDate &end);

// The quarter as of one day, with this week's share of what is left. Spent counts every
// expense in the range, any category or none. The left amounts are exact and may be negative.
struct QuarterWeek {
    BudgetQuarter quarter;
    qint64 moneyCents = 0;
    qint64 billsCents = 0;     // the monthly bills prorated to the quarter
    DecimalCents spentCents;   // in the quarter
    DecimalCents leftCents;    // money - bills - spent
    QDate weekStart, weekEnd;  // clipped to the quarter
    int weekNumber = 0, weekCount = 0;
    // What is left at the week's start, shared by day over the rest of the quarter, floored.
    qint64 weekAllowanceCents = 0;
    DecimalCents leftThisWeekCents;
    DecimalCents leftTodayCents;
};
// Empty unless the plan is Quarter, has quarter money, and budgetQuarterFor(plan, today) exists.
std::optional<QuarterWeek> buildQuarterWeek(const BudgetModel &model, const QDate &today);
