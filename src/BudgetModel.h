#pragma once

#include "BudgetPeriod.h"
#include "CategoryRules.h"
#include "DecimalCents.h"
#include "DiningPoints.h"
#include "Subscriptions.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cstddef>
#include <numeric>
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
    std::optional<int> dueDay;  // day of the month, 1 to 31; empty when the student gave none
};

// The next date a bill with this due day falls due, counting today: the due day in today's
// month, or in the next month once it has passed. A day past a month's end means its last day.
QDate nextDueDate(int dueDay, const QDate &today);

// What the student told the first-run setup, per month. Both parts are optional: some
// students give no amount, and some have no fixed bills.
struct IncomePlan {
    // Income, allowance, or the most the student wants to spend each month; empty when not given.
    std::optional<qint64> monthlyMoneyCents;
    QVector<FixedBill> bills;

    qint64 billsCents() const;
};

// How the student budgets: by calendar month with the monthly money (the default), or by
// quarter with one lump sum spread over the quarter's weeks.
struct BudgetPeriodPlan {
    BudgetPeriodKind kind = BudgetPeriodKind::Monthly;
    std::optional<qint64> quarterMoneyCents;  // the lump sum for each quarter; empty when not given
    QDate customStart, customEnd;  // for days past SCU's known quarters; both null or both valid
};

// How an expense was paid. Points and Dining Plus are prepaid: they move a dining balance and
// never count as spending. An Expense only records its payment; expensePaymentFor picks it.
enum class ExpensePayment { Card, DiningPoints, DiningPlus };

struct Expense {
    DecimalCents amountCents;  // exact, may hold a fraction of a cent (whole cents when prepaid)
    QDate date;
    QString category;  // trimmed; empty means uncategorized (saved before categories existed)
    QStringList tags;  // trimmed, non-empty, and unique without regard to case
    QString name;  // trimmed, at most maxExpenseNameLength; empty for unnamed expenses
    QString note;  // trimmed, at most maxExpenseNoteLength
    ExpensePayment paidWith = ExpensePayment::Card;
};

// True for an expense paid by card or cash: the only kind spending totals, budgets and alerts add up.
bool countsAsSpending(const Expense &expense);

// The name of the card expense a Dining Plus Add money saves beside its top-up.
inline const QString kDiningPlusExpenseName = QStringLiteral("Dining Plus");
// For each dining entry (same index), the expense its top-up saved, or -1. They link when the
// expense is a card expense named kDiningPlusExpenseName in `category` on the same date for the
// exact amount; identical pairs link in order, the n-th such top-up with the n-th such expense.
QVector<qsizetype> diningTopUpLinks(const QVector<DiningEntry> &entries,
                                    const QVector<Expense> &expenses, const QString &category);

// An expense in Dining points is paid with points, or Dining Plus when chosen; any other is
// paid by card.
ExpensePayment expensePaymentFor(const QString &category, bool diningPlus);

// A budget at or past this share of its amount is near its limit.
constexpr int kNearLimitPercent = 80;
// How full a budget's progress bar is, 0 to 100: only 0 spent is 0, and only a spent amount at or
// over the limit is 100.
int spendingPercent(const DecimalCents &spent, qint64 limitCents);
// The share of limitCents that spent is, 0 to 1; 0 for a limit of nothing, so a bar never divides by zero.
double spentShare(const DecimalCents &spent, qint64 limitCents);

// Indices newest date first; on the same date the later entry (higher index) comes first.
template <typename Item>
QVector<qsizetype> newestFirst(const QVector<Item> &items) {
    QVector<qsizetype> order(items.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&items](qsizetype a, qsizetype b) {
        const QDate &dateA = items.at(a).date;
        const QDate &dateB = items.at(b).date;
        return dateA != dateB ? dateA > dateB : a > b;
    });
    return order;
}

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
    // as "Monthly money".
    static std::optional<qint64> parseWholeCents(const QString &amountDollars,
                                                 const QString &label, QString *error = nullptr);

    // Empty until the first-run setup is answered. A skipped setup is a plan with no monthly
    // money and no bills, so the app knows not to ask again.
    const std::optional<IncomePlan> &incomePlan() const { return incomePlan_; }
    // Rejects a negative amount, a bill without a name, and bills that add up past qint64.
    bool setIncomePlan(const IncomePlan &plan, QString *error = nullptr);

    const BudgetPeriodPlan &periodPlan() const { return periodPlan_; }
    // Rejects negative quarter money, only one custom date, an invalid date, an end before the
    // start, and custom dates spanning more than 366 days, start and end included.
    bool setPeriodPlan(const BudgetPeriodPlan &plan, QString *error = nullptr);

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
    // replaceExpense keeps the expense's payment; a prepaid one refuses a fraction of a cent.
    const QVector<Expense> &expenses() const { return expenses_; }  // entry order
    // Refuses Points or Dining Plus for an amount with a fraction of a cent; Card always works.
    bool setExpensePayment(qsizetype index, ExpensePayment paidWith, QString *error = nullptr);
    // Removes one expense and its exact amount from total spending; the rest keep their order.
    bool removeExpense(qsizetype index, QString *error = nullptr);
    // The sum of the expenses that count as spending (prepaid ones are left out).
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
    // Whether the Rules page shows each of its two sections folded. A display preference only.
    bool yourRulesCollapsed() const { return yourRulesCollapsed_; }
    void setYourRulesCollapsed(bool collapsed) { yourRulesCollapsed_ = collapsed; }
    bool builtInRulesCollapsed() const { return builtInRulesCollapsed_; }
    void setBuiltInRulesCollapsed(bool collapsed) { builtInRulesCollapsed_ = collapsed; }

    // Dining quarters in the order they were added. A quarter's dates may not share a day
    // with another's; its name is stored trimmed.
    const QVector<DiningQuarter> &diningQuarters() const { return diningQuarters_; }
    bool addDiningQuarter(const DiningQuarter &q, QString *error = nullptr);
    bool updateDiningQuarter(qsizetype index, const DiningQuarter &q, QString *error = nullptr);
    // Dining entries in entry order, places stored trimmed: Dining Plus top-ups and adjustments
    // only, since purchases are expenses. Not checked against quarter dates, so a later quarter
    // edit can never make a saved file fail to load.
    const QVector<DiningEntry> &diningEntries() const { return diningEntries_; }
    // What the dining math reads: diningEntries(), then one Purchase per prepaid expense in
    // expense order (its wallet, date, whole-cent amount and name as the place).
    QVector<DiningEntry> diningLedger() const;
    bool addDiningEntry(const DiningEntry &e, QString *error = nullptr);
    bool replaceDiningEntry(qsizetype index, const DiningEntry &e, QString *error = nullptr);
    bool removeDiningEntry(qsizetype index, QString *error = nullptr);
    // For each dining entry (same index), the card expense its top-up saved in Dining points, or -1.
    QVector<qsizetype> topUpLinks() const;
    // The prepaid expenses' indices in expense order: diningLedger() lists one Purchase for each,
    // after the dining entries.
    QVector<qsizetype> prepaidExpenseIndices() const;
    bool diningCardHidden() const { return diningCardHidden_; }
    void setDiningCardHidden(bool hidden) { diningCardHidden_ = hidden; }

    // Monthly subscriptions in the order added, name and category stored trimmed.
    const QVector<Subscription> &subscriptions() const { return subscriptions_; }
    // Rejects an empty name, one over 60 characters, an amount of $0.00 or less, a day outside
    // 1..31, a name another subscription has (ignoring case), a last charged month that is not
    // a valid first day, and amounts adding up past qint64.
    bool addSubscription(const Subscription &s, QString *error = nullptr);
    // The same rules; its own name doesn't clash.
    bool replaceSubscription(qsizetype index, const Subscription &s, QString *error = nullptr);
    // Expenses, including its past charges, stay as they are.
    bool removeSubscription(qsizetype index, QString *error = nullptr);
    // Appends the next charge as an expense (name, amount, category, no tags, no note) dated
    // nextSubscriptionCharge(s), and moves lastChargedMonth one month on. The only way the month moves.
    bool chargeSubscription(qsizetype index, QString *error = nullptr);
    // Charges the subscription at index for every month due on or before today. Returns how many
    // charges it added, or nothing with the reason in *error.
    std::optional<int> chargeDueSubscription(qsizetype index, const QDate &today,
                                             QString *error = nullptr);
    // chargeDueSubscription for every subscription in order: the charges added in all, or nothing
    // with the reason in *error at the first failure (earlier subscriptions stay charged).
    std::optional<int> chargeDueSubscriptions(const QDate &today, QString *error = nullptr);
    qint64 subscriptionsMonthlyCents() const;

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
    BudgetPeriodPlan periodPlan_;
    DecimalCents spendingCents_;
    QVector<CategoryRule> rules_;
    QStringList disabledBuiltInRules_;
    bool yourRulesCollapsed_ = false;
    bool builtInRulesCollapsed_ = false;
    QVector<DiningQuarter> diningQuarters_;
    QVector<DiningEntry> diningEntries_;
    bool diningCardHidden_ = false;
    QVector<Subscription> subscriptions_;
};
