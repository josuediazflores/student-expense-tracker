#pragma once

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <array>

// View-ready values, so a display never needs a Model type to draw the screen.
struct BudgetRow {
    QString category;
    QString total;
    QString period;
    QString perDay;
    QString spent;    // matching expenses: this category, inside the period
    QString balance;  // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
    bool nearLimit = false;  // at least 80% spent but not over
    int spendingPercent = 0;
};

// A budget's current values, ready to fill the editing form.
struct BudgetForm {
    QString category;
    QString amount;  // plain dollars such as "80.00", so it can be typed back unchanged
    QDate startDate;
    QDate endDate;
};

// One line of the income-and-bills form, exactly as typed.
struct BillEntry {
    QString name;
    QString amount;
};

// The saved income and bills, ready to fill the form again.
struct IncomeForm {
    QString monthlyIncome;  // plain dollars such as "1200.00"; empty when none was given
    QVector<BillEntry> bills;
};

// A fixed monthly bill, formatted for the Recurring page.
struct BillRow {
    QString name;
    QString amount;  // "$650.00"
};

struct ExpenseForm {
    QString amount;  // plain dollar text, including any fractional cents
    QDate date;
    QString category;  // empty for an uncategorized expense
    QStringList tags;
    QString name;  // empty when the expense has no name
    QString note;
};

struct ExpenseRow {
    QString date;
    QString amount;
    QString category;  // "Uncategorized" when none was recorded
    QStringList tags;
    QDate dateValue;
    QString amountValue;  // exact plain dollar text for filtering
    QString name;  // empty when the expense has no name; pages show the category instead
};

struct BudgetDetails {
    QString category;
    QString period;
    QString totalBudget;
    QString totalSpent;
    QString plannedPerDay;  // the amount spread over every day of the period
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget = false;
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
    QString dailyAllowance;  // "$0.80/day": what is left spread over the days left
    bool nearLimit = false;  // at least 80% spent but not over
};

struct DailySpendingRow {
    QString day;
    QString amount;
    int percentOfPeak = 0;
};

struct DailySpendingWeek {
    QString period;
    QString total;
    bool hasEarlier = false;
    std::array<DailySpendingRow, 7> days;
};

struct WeeklySpendingBar {
    QString startLabel;
    QString period;
    QString amount;
    double fraction = 0;
};

struct WeeklySpending {
    static constexpr int weekCount = 4;

    QString period;
    QString total;
    QString middleTick;
    QString topTick;
    std::array<WeeklySpendingBar, weekCount> weeks;
    bool hasSpending = false;
};

struct BudgetScreen {
    QString totalBudget;
    QString totalSpending;
    QString remaining;
    QVector<BudgetRow> budgets;
    QStringList activeBudgetCategories;  // unique categories with a budget active today
    QVector<ExpenseRow> expenses;  // newest first
    int spendingPercent = 0;
    QVector<ActiveBudgetRow> activeBudgets;  // soonest end date first
    QString dailyAllowance;  // the active budgets' allowances added up; empty when none
    WeeklySpending weeklySpending;
    QDate asOf;

    // From the income-and-bills setup, per month. Each is empty when the student left it out.
    QString monthlyIncome;
    QString monthlyBills;     // fixed bills added up
    QVector<BillRow> bills;   // in the order they were entered
    QString leftAfterBills;   // income minus fixed bills; needs an income
    bool billsExceedIncome = false;
    // This calendar month, measured against income minus bills. Empty without an income.
    QString monthSpending;      // every expense dated this month
    QString leftThisMonth;      // income minus bills minus monthSpending; may be negative
    int monthSpendingPercent = 0;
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
    // Asks for monthly income and fixed bills, right after the student's first budget is
    // added, unless they already answered. The answer comes back
    // later through BudgetController::saveIncomePlan or skipIncomeSetup.
    virtual void askIncomeSetup() = 0;
};
