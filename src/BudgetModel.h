#pragma once

#include "CategoryRules.h"
#include "DecimalCents.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstddef>
#include <optional>
#include <type_traits>

struct Budget {
    QString category;
    qint64 amountCents;
    QDate startDate;
    QDate endDate;

    double amountPerDay() const;
};

// A bill that costs the same every month, such as rent or a phone plan.
struct FixedBill {
    QString name;  // trimmed, never empty
    qint64 amountCents;
};

// What the student told the first-run setup, per month. Both parts are optional: a student
// on an irregular allowance has no monthly income, and some students have no fixed bills.
struct IncomePlan {
    std::optional<qint64> monthlyIncomeCents;
    QVector<FixedBill> bills;

    qint64 billsCents() const;
};

struct Expense {
    DecimalCents amountCents;  // exact, may hold a fraction of a cent
    QDate date;
    QString category;  // trimmed; empty means uncategorized (saved before categories existed)
    QStringList tags;  // trimmed, non-empty, and unique without regard to case
    QString name;  // trimmed, at most maxExpenseNameLength; empty for unnamed expenses
    QString note;  // trimmed, at most maxExpenseNoteLength
};

constexpr qsizetype maxExpenseNameLength = 60;
constexpr qsizetype maxExpenseNoteLength = 500;

class BudgetModel {
public:
    // Rejects a budget whose category (trimmed, any case) already has a budget on any of
    // the same days, and sets *conflictIndex to the first such budget; otherwise to -1.
    bool addBudget(const Budget &budget, QString *error = nullptr,
                   qsizetype *conflictIndex = nullptr);
    // Same rules as addBudget, but only rejects an overlap the old budget did not already have.
    bool replaceBudget(qsizetype index, const Budget &budget, QString *error = nullptr);
    // For the store's load only: keeps saved data that predates the overlap rule, so it
    // applies every addBudget rule except that one.
    bool restoreBudget(const Budget &budget, QString *error = nullptr);
    const QVector<Budget> &budgets() const { return budgets_; }
    qint64 totalCents() const;
    bool updateBudgetAmount(qsizetype index, qint64 amountCents, QString *error = nullptr);
    // Removes one budget; the rest keep their order and every expense stays as it is.
    bool removeBudget(qsizetype index, QString *error = nullptr);
    // Typed budget text becomes whole cents here so no caller needs a double.
    static std::optional<qint64> parseBudgetAmount(const QString &amountDollars,
                                                   QString *error = nullptr);
    // The same parsing for any whole-cent amount; `label` names it in error messages, such
    // as "Monthly income".
    static std::optional<qint64> parseWholeCents(const QString &amountDollars,
                                                 const QString &label, QString *error = nullptr);

    // Empty until the first-run setup is answered. A skipped setup is a plan with no income
    // and no bills, so the app knows not to ask again.
    const std::optional<IncomePlan> &incomePlan() const { return incomePlan_; }
    // Rejects a negative amount, a bill without a name, and bills that add up past qint64.
    bool setIncomePlan(const IncomePlan &plan, QString *error = nullptr);

    // Dollar text avoids precision already lost by upstream floating-point math.
    bool addExpense(const QString &amountDollars, QString *error = nullptr);
    bool addExpense(const char *amountDollars, QString *error = nullptr);
    bool addExpense(std::nullptr_t, QString *error = nullptr);
    // The overloads above record today's date; these record the given one.
    bool addExpense(const QString &amountDollars, const QDate &date, QString *error = nullptr);
    bool addExpense(const char *amountDollars, const QDate &date, QString *error = nullptr);
    bool addExpense(std::nullptr_t, const QDate &date, QString *error = nullptr);
    // The overloads above record no category.
    bool addExpense(const QString &amountDollars, const QDate &date, const QString &category,
                    QString *error = nullptr);
    bool addExpense(const QString &amountDollars, const QDate &date, const QString &category,
                    const QStringList &tags, QString *error = nullptr);
    bool addExpense(const QString &amountDollars, const QDate &date, const QString &category,
                    const QStringList &tags, const QString &name, const QString &note,
                    QString *error = nullptr);

private:
    template <typename Amount>
    static constexpr bool isNonTextAmount =
        !std::is_same_v<std::decay_t<Amount>, QString> &&
        !std::is_convertible_v<std::decay_t<Amount>, const char *> &&
        !std::is_same_v<std::decay_t<Amount>, std::nullptr_t>;

public:
    // Reject numeric inputs before an implicit conversion can lose precision or units.
    template <typename Amount, std::enable_if_t<isNonTextAmount<Amount>, int> = 0>
    bool addExpense(const Amount &amount, QString *error = nullptr) {
        return addExpense(amount, QDate::currentDate(), error);
    }

    template <typename Amount, std::enable_if_t<isNonTextAmount<Amount>, int> = 0>
    bool addExpense(const Amount &amount, const QDate &date, QString *error = nullptr) {
        return addExpense(amount, date, QString(), error);
    }

    template <typename Amount, std::enable_if_t<isNonTextAmount<Amount>, int> = 0>
    bool addExpense(const Amount &, const QDate &, const QString &, QString *error = nullptr) {
        if (error) *error = QStringLiteral("Enter the expense as decimal text in dollars.");
        return false;
    }

    bool replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                        const QString &category, QString *error = nullptr);
    // The overloads without a name and note keep the expense's current ones.
    bool replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                        const QString &category, const QStringList &tags,
                        QString *error = nullptr);
    bool replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                        const QString &category, const QStringList &tags, const QString &name,
                        const QString &note, QString *error = nullptr);
    const QVector<Expense> &expenses() const { return expenses_; }  // entry order
    // Removes one expense and its exact amount from total spending; the rest keep their order.
    bool removeExpense(qsizetype index, QString *error = nullptr);
    const DecimalCents &totalSpendingCents() const { return spendingCents_; }
    DecimalCents remainingBudgetCents() const;

    // The student's category rules, in the order they are checked. Each needs a match text
    // of at least minRuleMatchLength characters, unique ignoring case and extra spaces, and a
    // category from ruleCategories(). Stored match text is trimmed with inner spaces
    // collapsed; the category is stored as ruleCategories() spells it.
    const QVector<CategoryRule> &rules() const { return rules_; }
    bool addRule(const CategoryRule &rule, QString *error = nullptr);
    bool updateRule(qsizetype index, const CategoryRule &rule, QString *error = nullptr);
    // Moves the rule at `from` so it ends up at `to`; the others keep their order.
    bool moveRule(qsizetype from, qsizetype to, QString *error = nullptr);
    bool removeRule(qsizetype index, QString *error = nullptr);
    // Built-in rules the student turned off, by their match text as builtInCategoryRules()
    // spells it. Built-in rules can be turned off but never deleted.
    const QStringList &disabledBuiltInRules() const { return disabledBuiltInRules_; }
    // Rejects a match text that names no built-in rule.
    bool setBuiltInRuleEnabled(const QString &matchText, bool enabled, QString *error = nullptr);

private:
    // The rules every budget must pass; otherBudgetsCents is the total it is added to.
    static bool checkBudget(const Budget &budget, qint64 otherBudgetsCents, QString *error);
    // index == expenses_.size() appends. Replacements keep their original entry order.
    bool writeExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                      const QString &category, const QStringList &tags, const QString &name,
                      const QString &note, QString *error);
    QVector<Budget> budgets_;
    QVector<Expense> expenses_;
    std::optional<IncomePlan> incomePlan_;
    DecimalCents spendingCents_;
    QVector<CategoryRule> rules_;
    QStringList disabledBuiltInRules_;

public:
    // What the student plans to spend each month, shared by their category budgets. Empty
    // until they set one; then the monthly budget is the category budgets added up.
    const std::optional<qint64> &monthlyBudgetCents() const { return monthlyBudgetCents_; }
    // Rejects an amount of zero or less. std::nullopt clears it.
    bool setMonthlyBudgetCents(std::optional<qint64> cents, QString *error = nullptr);

private:
    std::optional<qint64> monthlyBudgetCents_;
};
