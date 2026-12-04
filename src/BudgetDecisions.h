#pragma once

// The rules for the decision sheet: when a change would quietly cost the student something,
// what the sheet says, and what each button saves. Qt Core only. Each check takes the model
// as it is and the model with the change applied, and returns the decision or nothing.

#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "DecimalCents.h"

#include <QDate>
#include <QSet>
#include <QString>
#include <QVector>

#include <optional>

// A question for the student and the model each answer saves.
struct BudgetDecision {
    DecisionPrompt prompt;
    std::optional<BudgetModel> left;   // empty: Left saves nothing and the editor stays open
    std::optional<BudgetModel> right;
    QString leftMessage;    // shown when Left saves nothing; may be empty
    QString savedMessage;   // shown after either answer saves
    qsizetype expenseIndex = -1;  // the changed expense, so its budget standing is shown too
    QString overBudget;     // an expense taking a budget over: that budget's budgetKey; else empty
    QString askedOn;        // the model's fingerprint when asked
};

// A new or changed category budget at `index` in `after`: lowered below what it has spent, or
// taking the worst month it touches further below zero left to budget. An index past the end
// of `before` is a new budget.
std::optional<BudgetDecision> decideBudgetChange(const BudgetModel &before,
                                                 const BudgetModel &after, qsizetype index,
                                                 const QString &savedMessage);
// A change to the monthly money or bills that leaves today's month below zero left to budget,
// and lower than before (or before had no monthly money).
std::optional<BudgetDecision> decidePlanChange(const BudgetModel &before, const BudgetModel &after,
                                               const QString &savedMessage,
                                               const QDate &today = QDate::currentDate());
// A new or edited expense at `index` in `after` taking a category over. A budget whose key is in
// `alreadyAsked` is not asked about again.
std::optional<BudgetDecision> decideExpenseChange(const BudgetModel &before,
                                                  const BudgetModel &after, qsizetype index,
                                                  const QString &savedMessage,
                                                  const QSet<QString> &alreadyAsked);
// False once anything in the model changed after the decision was asked.
bool stillCurrent(const BudgetDecision &decision, const BudgetModel &model);
// Names a budget by its category (any case) and dates, which raising it to cover an expense
// keeps.
QString budgetKey(const Budget &budget);

// Shared with the controller, so the sheet and the screens show the same amounts.
// Exact dollars from exact cents: "$1,234.50", "$12.345", "-$0.005".
QString formatMoney(const DecimalCents &cents);
// Whole, non-negative cents as plain dollars that can be typed back: 12050 is "120.50".
QString plainDollars(qint64 cents);
bool matchesBudget(const Expense &expense, const Budget &budget);
DecimalCents spentOn(const Budget &budget, const QVector<Expense> &expenses);
