#pragma once

// Figures and text that BudgetController.cpp and HomeScreen.cpp both build screens from.
// Defined in BudgetController.cpp. Not for the View: it only sees BudgetDisplay.h.

#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "DecimalCents.h"

#include <QDate>
#include <QLocale>
#include <QString>
#include <QVector>

#include <optional>

namespace ControllerFormat {

QString formatDate(const QDate &date);  // "Dec 2, 2026"

// "Nov 29–Dec 5": the start and end of a period, the year left out when it is the same.
QString shortPeriod(const QDate &start, const QDate &end);

// A chart's top tick and its half, rounded to 1, 2, 2.5, or 5 times a power of ten so the
// tallest bar sits in the upper half.
struct ChartScale {
    double top = 0;
    QString topTick;
    QString middleTick;
};
ChartScale chartScale(double peakDollars, const QLocale &currency);

// How a budget stands against its matching spending, as view-ready text.
struct BudgetStanding {
    DecimalCents spent;
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget;
    int percent;       // of the amount spent, capped at 100
    bool nearLimit;    // at least 80% spent but not over
};
BudgetStanding standingOf(const Budget &budget, const QVector<Expense> &expenses);

// What can be spent each day from today through the budget's last day, both included,
// without going over. Rounded down to whole cents so following it never overspends.
qint64 dailyAllowanceCents(const BudgetStanding &standing, const Budget &budget,
                           const QDate &today);

// "$50.00 left to budget" plus `suffix`, or "$40.00 over your monthly money".
QString leftToBudgetLine(const DecimalCents &left, const QString &suffix);

constexpr int kDaysPerWeek = 7;

QString weekdayDate(const QDate &date);  // "Thu, Dec 3"
QString monthDay(const QDate &date);     // "Dec 3"
// Dining points read like money without the $: "1,204.50", "-12.50".
QString points(qint64 cents);

// The quarter the Dining page and Home card show: the one whose dates hold today, else the
// latest one that ended before today, else the earliest one that starts after today; empty
// with no quarters.
std::optional<qsizetype> currentDiningQuarter(const QVector<DiningQuarter> &quarters,
                                              const QDate &today);
BudgetStatus budgetStatusOf(DiningStatus status);
QString statusText(BudgetStatus status);  // "On track", "Watch", "Over"

}  // namespace ControllerFormat
