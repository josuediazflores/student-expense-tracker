#pragma once

#include <QString>
#include <QVector>

// View-ready values, so a display never needs a Model type to draw the screen.
struct BudgetRow {
    QString category;
    QString total;
    QString period;
    QString perDay;
};

struct ExpenseRow {
    QString date;
    QString amount;
    QString category;  // "Uncategorized" when none was recorded
};

struct BudgetDetails {
    QString category;
    QString period;
    QString totalSpent;
    QVector<ExpenseRow> expenses;  // newest first
};

struct ActiveBudgetRow {
    int shownRow;
    QString category;
    QString endDate;
    QString spending;
    QString balance;
    int spendingPercent;
    bool overBudget;
    QString dailyPace;  // "$8.33/day planned, $4.78/day so far, $10.25/day left for 12 days"
};

// One bar of a spending chart: a month or a day.
struct ChartBar {
    QString label;      // "Nov" or "5"
    QString longLabel;  // "November 2026" or "Dec 5, 2026"
    QString total;      // empty for a day that has not happened yet
    int barPercent;     // share of the largest bar, 0 to 100
};

struct CategoryRow {
    QString category;
    QString total;
    QString share;     // "42%" of this month's spending
    int sharePercent;  // the same share as a number, 0 to 100
};

struct SpendingSummary {
    QString monthName;       // "December"
    QString thisMonth;       // spending so far this month
    QString change;          // "Up $20.00 (14%) from November"
    int trend = 0;           // 1 when spending went up, -1 when it went down, otherwise 0
    QString monthlyAverage;  // average month, counted from the first month with spending
    QString averageNote;     // "Over the last 4 months"
    QString dailyAverage;    // this month's spending divided by the days so far
    QString topCategory;     // "None yet" when nothing was spent this month
    QString topCategoryTotal;
};

struct BudgetScreen {
    QString totalBudget;
    QString totalSpending;
    QString remaining;
    QVector<BudgetRow> budgets;
    QVector<ExpenseRow> expenses;  // newest first
    int spendingPercent = 0;
    QVector<ActiveBudgetRow> activeBudgets;  // soonest end date first
    QVector<ChartBar> months;  // the last six months, oldest first, ending with this month
    QVector<ChartBar> days;    // every day of this month, first day first
    QVector<CategoryRow> categories;  // this month, most spending first
    SpendingSummary summary;
};

// The user's answer to a duplicate-budget question.
enum class ConflictChoice { UpdateExisting, ChooseAnotherCategory, Cancel };

// The user's answer to a delete confirmation.
enum class DeleteChoice { Delete, Cancel };

// The controller pushes updates through this interface; the Model never sees it.
class BudgetDisplay {
public:
    virtual ~BudgetDisplay() = default;
    virtual void showScreen(const BudgetScreen &screen) = 0;
    virtual void showMessage(const QString &text, bool isError) = 0;
    // Asks how to handle a budget that clashes with an existing one. The answer comes back
    // later through BudgetController::resolveBudgetConflict.
    virtual void askBudgetConflict(const QString &message) = 0;
    // Asks the user to confirm deleting the item the message names. The answer comes back
    // later through BudgetController::resolveDelete.
    virtual void askDeleteConfirmation(const QString &message) = 0;
};
