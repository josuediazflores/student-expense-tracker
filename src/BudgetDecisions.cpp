#include "BudgetDecisions.h"

#include "BudgetSummary.h"
#include "CategoryRules.h"

#include <QChar>
#include <QDate>
#include <QStringList>

#include <algorithm>
#include <limits>
#include <utility>

QString formatMoney(const DecimalCents &cents) {
    // Shifting the decimal point in digits keeps fractions of a cent that a double would round.
    QString dollars = cents.toDollarsString();
    const bool negative = dollars.startsWith(QLatin1Char('-'));
    if (negative) dollars.remove(0, 1);

    const qsizetype point = dollars.indexOf(QLatin1Char('.'));
    QString whole = point < 0 ? dollars : dollars.left(point);
    const QString fraction = point < 0 ? QString() : dollars.mid(point + 1);
    for (qsizetype i = whole.size() - 3; i > 0; i -= 3) whole.insert(i, QLatin1Char(','));

    return (negative ? QStringLiteral("-$") : QStringLiteral("$")) + whole + QLatin1Char('.') +
           fraction.leftJustified(2, QLatin1Char('0'));
}

QString plainDollars(qint64 cents) {
    return QStringLiteral("%1.%2").arg(cents / 100).arg(cents % 100, 2, 10, QLatin1Char('0'));
}

bool matchesBudget(const Expense &expense, const Budget &budget) {
    return expense.date >= budget.startDate && expense.date <= budget.endDate &&
           expense.category.compare(budget.category, Qt::CaseInsensitive) == 0;
}

DecimalCents spentOn(const Budget &budget, const QVector<Expense> &expenses) {
    DecimalCents spent;
    for (const Expense &expense : expenses) {
        if (matchesBudget(expense, budget)) spent = spent + expense.amountCents;
    }
    return spent;
}

namespace {
// Every saved value, so any change made after asking shows up as a different text.
QString fingerprint(const BudgetModel &model) {
    QStringList parts;
    const auto add = [&parts](const QStringList &fields) {
        parts.append(fields.join(QChar(0x1F)));
    };
    for (const Budget &budget : model.budgets())
        add({QStringLiteral("budget"), budget.category, QString::number(budget.amountCents),
             budget.startDate.toString(Qt::ISODate), budget.endDate.toString(Qt::ISODate)});
    for (const Expense &expense : model.expenses())
        add({QStringLiteral("expense"), expense.amountCents.toString(),
             expense.date.toString(Qt::ISODate), expense.category,
             expense.tags.join(QChar(0x1D)), expense.name, expense.note});
    if (const auto &plan = model.incomePlan()) {
        add({QStringLiteral("income"), plan->monthlyIncomeCents
                                           ? QString::number(*plan->monthlyIncomeCents)
                                           : QStringLiteral("none")});
        for (const FixedBill &bill : plan->bills)
            add({QStringLiteral("bill"), bill.name, QString::number(bill.amountCents)});
    }
    if (const auto &monthly = model.monthlyBudgetCents())
        add({QStringLiteral("monthly"), QString::number(*monthly)});
    for (const CategoryRule &rule : model.rules())
        add({QStringLiteral("rule"), rule.matchText, rule.category});
    add({QStringLiteral("disabled"), model.disabledBuiltInRules().join(QChar(0x1D))});
    return parts.join(QChar(0x1E));
}

std::optional<qint64> incomeOf(const BudgetModel &model) {
    const auto &plan = model.incomePlan();
    return plan ? plan->monthlyIncomeCents : std::nullopt;
}

qint64 billsOf(const BudgetModel &model) {
    return model.incomePlan() ? model.incomePlan()->billsCents() : 0;
}

// Income minus bills minus the monthly budget. Exact decimals, so it cannot overflow.
DecimalCents savingsFrom(qint64 income, qint64 bills, qint64 monthly) {
    return DecimalCents(income) - DecimalCents(bills) - DecimalCents(monthly);
}

// "$700" or "$60.50": whole dollars drop their cents so a label fits its button.
QString shortMoney(qint64 cents) {
    QString text = formatMoney(DecimalCents(cents));
    if (text.endsWith(QStringLiteral(".00"))) text.chop(3);
    return text;
}

// "$100.00 left" or "$50.00 short".
QString leftOrShort(const DecimalCents &savings) {
    if (savings.isNegative())
        return QStringLiteral("%1 short").arg(formatMoney(DecimalCents() - savings));
    return QStringLiteral("%1 left").arg(formatMoney(savings));
}

BudgetDecision decisionOn(const BudgetModel &before, DecisionPrompt prompt,
                          const QString &savedMessage) {
    BudgetDecision decision;
    decision.prompt = std::move(prompt);
    decision.savedMessage = savedMessage;
    decision.askedOn = fingerprint(before);
    return decision;
}

// Scenario 3: the change would spend more than the student earns. It replaces the sheet of
// the scenario that led here, and Right saves that scenario's change.
BudgetDecision spendMoreThanEarned(const BudgetModel &before, const DecimalCents &savingsBefore,
                                   const DecimalCents &savingsAfter, BudgetModel change,
                                   const QString &savedMessage) {
    DecisionPrompt prompt;
    prompt.title = QStringLiteral("You'd spend more than you earn");
    prompt.beforeLabel = QStringLiteral("Each month");
    prompt.before = leftOrShort(savingsBefore);
    prompt.after = leftOrShort(savingsAfter);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("Your bills and monthly budget would come to %1 more than "
                                   "your income.")
                        .arg(formatMoney(DecimalCents() - savingsAfter));
    prompt.leftLabel = QStringLiteral("Go back");
    prompt.rightLabel = QStringLiteral("I'll cover it");
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.right = std::move(change);
    return decision;
}

QDate firstOfMonth(const QDate &day) { return QDate(day.year(), day.month(), 1); }

// How far the categories go past the monthly budget in the worst month the budget touches;
// zero or less when every month fits. A budget counts in full in each month, as on the
// Budgets tab.
qint64 worstGap(const BudgetModel &model, const Budget &budget, qint64 monthly) {
    // The budgets counted in a month change only in a month where one starts or the month
    // after one ends, so those months (and the first) are the only ones to check. A budget
    // running for centuries stays a handful of checks.
    const QDate first = firstOfMonth(budget.startDate);
    QVector<QDate> months{first};
    for (const Budget &other : model.budgets()) {
        for (const QDate &month : {firstOfMonth(other.startDate),
                                   firstOfMonth(other.endDate).addMonths(1)}) {
            if (month > first && month <= budget.endDate) months.append(month);
        }
    }
    std::sort(months.begin(), months.end());
    months.erase(std::unique(months.begin(), months.end()), months.end());

    qint64 worst = std::numeric_limits<qint64>::min();
    for (const QDate &month : months) {
        const qint64 assigned = buildBudgetMonth(model, month.year(), month.month(), month).assignedCents;
        worst = std::max(worst, assigned - monthly);
    }
    return worst;
}

// Scenario 1: the categories add up past the monthly budget.
std::optional<BudgetDecision> overMonthlyBudget(const BudgetModel &before, const BudgetModel &after,
                                                qsizetype index, const QString &savedMessage) {
    const std::optional<qint64> monthly = after.monthlyBudgetCents();
    if (!monthly) return std::nullopt;
    const Budget &budget = after.budgets().at(index);
    const qint64 gap = worstGap(after, budget, *monthly);
    if (gap <= 0 || gap <= worstGap(before, budget, *monthly)) return std::nullopt;

    // The raised amount is the worst month's categories added up, so it fits in qint64.
    const qint64 raisedMonthly = *monthly + gap;
    BudgetModel raised = after;
    raised.setMonthlyBudgetCents(raisedMonthly);

    DecisionPrompt prompt;
    prompt.title = QStringLiteral("This goes over your monthly budget");
    if (const auto income = incomeOf(after)) {
        const DecimalCents savingsBefore = savingsFrom(*income, billsOf(after), *monthly);
        const DecimalCents savingsAfter = savingsFrom(*income, billsOf(after), raisedMonthly);
        if (savingsAfter.isNegative())
            return spendMoreThanEarned(before, savingsBefore, savingsAfter, std::move(raised),
                                       savedMessage);
        prompt.beforeLabel = QStringLiteral("Monthly savings");
        prompt.before = formatMoney(savingsBefore);
        prompt.after = formatMoney(savingsAfter);
        prompt.leftLabel = QStringLiteral("Keep my savings");
        prompt.rightLabel = QStringLiteral("Save less");
    } else {
        prompt.beforeLabel = QStringLiteral("Monthly budget");
        prompt.before = formatMoney(DecimalCents(*monthly));
        prompt.after = formatMoney(DecimalCents(raisedMonthly));
        prompt.leftLabel = QStringLiteral("Keep %1").arg(shortMoney(*monthly));
        prompt.rightLabel = QStringLiteral("Raise budget");
    }
    prompt.reason = QStringLiteral("%1 would be %2 more than your %3 monthly budget has room for.")
                        .arg(budget.category, shortMoney(gap), shortMoney(*monthly));
    const qint64 fit = budget.amountCents - gap;
    if (fit > 0) prompt.fitAmount = plainDollars(fit);

    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    if (fit <= 0)
        decision.leftMessage = QStringLiteral("Your other budgets already use all of your %1 "
                                              "monthly budget.")
                                   .arg(shortMoney(*monthly));
    decision.right = std::move(raised);
    return decision;
}

// Scenario 7: a category budget lowered below what has already been spent in it.
std::optional<BudgetDecision> belowSpent(const BudgetModel &before, const BudgetModel &after,
                                         qsizetype index, const QString &savedMessage) {
    if (index >= before.budgets().size()) return std::nullopt;
    const Budget &old = before.budgets().at(index);
    const Budget &budget = after.budgets().at(index);
    const DecimalCents spent = spentOn(budget, after.expenses());
    const DecimalCents limit(budget.amountCents);
    if (budget.amountCents >= old.amountCents || spent <= limit) return std::nullopt;

    DecisionPrompt prompt;
    prompt.title = QStringLiteral("%1 has already spent %2").arg(budget.category, formatMoney(spent));
    prompt.beforeLabel = QStringLiteral("%1 left").arg(budget.category);
    prompt.before = formatMoney(DecimalCents(old.amountCents) - spentOn(old, before.expenses()));
    prompt.after = formatMoney(limit - spent);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("At %1, %2 would already be %3 over.")
                        .arg(shortMoney(budget.amountCents), budget.category,
                             formatMoney(spent - limit));
    prompt.leftLabel = QStringLiteral("Go back");
    prompt.rightLabel = QStringLiteral("Set %1 anyway").arg(shortMoney(budget.amountCents));
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.right = after;
    return decision;
}

// Scenario 5: income lowered below bills plus the monthly budget. Both answers save it.
std::optional<BudgetDecision> budgetNoLongerFits(const BudgetModel &before,
                                                 const BudgetModel &after,
                                                 const QString &savedMessage) {
    const auto oldIncome = incomeOf(before);
    const auto income = incomeOf(after);
    const std::optional<qint64> monthly = after.monthlyBudgetCents();
    if (!oldIncome || !income || !monthly || *income >= *oldIncome) return std::nullopt;
    const DecimalCents savingsAfter = savingsFrom(*income, billsOf(after), *monthly);
    if (!savingsAfter.isNegative()) return std::nullopt;

    DecisionPrompt prompt;
    prompt.title = QStringLiteral("Your budget no longer fits");
    prompt.beforeLabel = QStringLiteral("Monthly savings");
    prompt.before = formatMoney(savingsFrom(*oldIncome, billsOf(before),
                                            before.monthlyBudgetCents().value_or(*monthly)));
    prompt.after = formatMoney(savingsAfter);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("Your bills and %1 monthly budget come to more than your %2 "
                                   "income.")
                        .arg(shortMoney(*monthly), shortMoney(*income));
    prompt.leftLabel = QStringLiteral("Fix my budget");
    prompt.leftOpensBudget = true;
    prompt.rightLabel = QStringLiteral("Keep for now");
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.left = after;
    decision.right = after;
    return decision;
}

// Monthly savings before and after a plan change, at the new income, so a raise is measured
// on its own when the income changes in the same save.
struct SavingsChange {
    DecimalCents before;
    DecimalCents after;
};

// Scenario 2: the monthly budget itself goes up.
BudgetDecision raisingLowersSavings(const BudgetModel &before, const BudgetModel &after,
                                    const SavingsChange &savings, const QString &savedMessage) {
    const qint64 oldMonthly = *before.monthlyBudgetCents();
    DecisionPrompt prompt;
    prompt.title = QStringLiteral("Raising your budget lowers savings");
    prompt.beforeLabel = QStringLiteral("Monthly savings");
    prompt.before = formatMoney(savings.before);
    prompt.after = formatMoney(savings.after);
    prompt.reason = QStringLiteral("Your monthly budget would go from %1 to %2.")
                        .arg(shortMoney(oldMonthly), shortMoney(*after.monthlyBudgetCents()));
    prompt.leftLabel = QStringLiteral("Keep my savings");
    prompt.rightLabel = QStringLiteral("Save less");
    prompt.fitAmount = plainDollars(oldMonthly);
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.right = after;
    return decision;
}

// Scenario 4: a new or higher fixed bill. Left sets the monthly budget so savings stay at the
// shown "before", which also undoes a budget raised in the same save. Not asked when that
// would leave nothing to budget.
std::optional<BudgetDecision> billLowersSavings(const BudgetModel &before,
                                                const BudgetModel &after,
                                                const SavingsChange &savings,
                                                qint64 monthlyBefore,
                                                const QString &savedMessage) {
    const qint64 increase = billsOf(after) - billsOf(before);
    // Both are non-negative, so the difference cannot overflow.
    const qint64 lowered = monthlyBefore - increase;
    if (lowered <= 0) return std::nullopt;
    BudgetModel kept = after;
    kept.setMonthlyBudgetCents(lowered);

    DecisionPrompt prompt;
    prompt.title = QStringLiteral("This bill lowers your savings");
    prompt.beforeLabel = QStringLiteral("Monthly savings");
    prompt.before = formatMoney(savings.before);
    prompt.after = formatMoney(savings.after);
    prompt.reason = QStringLiteral("Your bills go up %1 a month. A %2 monthly budget keeps your "
                                   "savings.")
                        .arg(shortMoney(increase), shortMoney(lowered));
    prompt.leftLabel = QStringLiteral("Lower my budget");
    prompt.rightLabel = QStringLiteral("Save less");
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.left = std::move(kept);
    decision.right = after;
    return decision;
}

// Scenario 6: the budget raised to cover what is spent, rounded up to whole cents, and the
// monthly budget raised by the same. Nothing when the raise does not fit.
std::optional<BudgetModel> raisedToCover(BudgetModel model, qsizetype budgetIndex,
                                         const DecimalCents &spent) {
    QString cents = spent.toString();
    const qsizetype point = cents.indexOf(QLatin1Char('.'));
    if (point >= 0) cents.truncate(point);
    bool ok = false;
    const qint64 whole = cents.toLongLong(&ok);
    if (!ok || (point >= 0 && whole == std::numeric_limits<qint64>::max())) return std::nullopt;
    const qint64 amount = whole + (point >= 0 ? 1 : 0);
    const qint64 raise = amount - model.budgets().at(budgetIndex).amountCents;
    if (!model.updateBudgetAmount(budgetIndex, amount)) return std::nullopt;
    if (const std::optional<qint64> monthly = model.monthlyBudgetCents()) {
        if (raise > std::numeric_limits<qint64>::max() - *monthly) return std::nullopt;
        model.setMonthlyBudgetCents(*monthly + raise);
    }
    return model;
}
}  // namespace

std::optional<BudgetDecision> decideBudgetChange(const BudgetModel &before,
                                                 const BudgetModel &after, qsizetype index,
                                                 const QString &savedMessage) {
    if (auto decision = belowSpent(before, after, index, savedMessage)) return decision;
    return overMonthlyBudget(before, after, index, savedMessage);
}

std::optional<BudgetDecision> decidePlanChange(const BudgetModel &before, const BudgetModel &after,
                                               const QString &savedMessage) {
    if (auto decision = budgetNoLongerFits(before, after, savedMessage)) return decision;

    const auto income = incomeOf(after);
    const std::optional<qint64> monthly = after.monthlyBudgetCents();
    if (!income || !monthly) return std::nullopt;
    const std::optional<qint64> oldMonthly = before.monthlyBudgetCents();
    const bool raisesBills = billsOf(after) > billsOf(before);
    const bool raisesBudget = oldMonthly && *monthly > *oldMonthly;
    if (!raisesBills && !raisesBudget) return std::nullopt;

    const qint64 monthlyBefore = oldMonthly.value_or(*monthly);
    const SavingsChange savings{savingsFrom(*income, billsOf(before), monthlyBefore),
                                savingsFrom(*income, billsOf(after), *monthly)};
    if (savings.after.isNegative())
        return spendMoreThanEarned(before, savings.before, savings.after, after, savedMessage);
    if (raisesBills) return billLowersSavings(before, after, savings, monthlyBefore, savedMessage);
    return raisingLowersSavings(before, after, savings, savedMessage);
}

std::optional<BudgetDecision> decideExpenseChange(const BudgetModel &before,
                                                  const BudgetModel &after, qsizetype index,
                                                  const QString &savedMessage,
                                                  const QSet<QString> &alreadyAsked) {
    // The same budget the saved-expense message reports on: the first one it counts toward.
    const Expense &expense = after.expenses().at(index);
    const QVector<Budget> &budgets = after.budgets();
    const auto match = std::find_if(budgets.cbegin(), budgets.cend(), [&expense](const Budget &budget) {
        return matchesBudget(expense, budget);
    });
    if (match == budgets.cend() || alreadyAsked.contains(budgetKey(*match))) return std::nullopt;
    const Budget &budget = *match;
    const DecimalCents limit(budget.amountCents);
    const DecimalCents spentBefore = spentOn(budget, before.expenses());
    const DecimalCents spentAfter = spentOn(budget, after.expenses());
    // Only the first time it goes over, so later expenses keep the usual warning.
    if (spentBefore > limit || spentAfter <= limit) return std::nullopt;
    std::optional<BudgetModel> covered = raisedToCover(after, match - budgets.cbegin(), spentAfter);
    if (!covered) return std::nullopt;

    const DecimalCents over = spentAfter - limit;
    DecisionPrompt prompt;
    prompt.title = QStringLiteral("%1 is %2 over").arg(budget.category, formatMoney(over));
    prompt.beforeLabel = QStringLiteral("%1 left").arg(budget.category);
    prompt.before = formatMoney(limit - spentBefore);
    prompt.after = formatMoney(limit - spentAfter);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("This expense takes %1 %2 past its %3 budget.")
                        .arg(budget.category, formatMoney(over), shortMoney(budget.amountCents));
    prompt.leftLabel = QStringLiteral("Leave it over");
    const bool hasSavings = incomeOf(after) && after.monthlyBudgetCents();
    prompt.rightLabel = hasSavings ? QStringLiteral("Cover from savings")
                                   : QStringLiteral("Raise %1").arg(budget.category);
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.left = after;
    decision.right = std::move(covered);
    decision.expenseIndex = index;
    decision.overBudget = budgetKey(budget);
    return decision;
}

bool stillCurrent(const BudgetDecision &decision, const BudgetModel &model) {
    return decision.askedOn == fingerprint(model);
}

QString budgetKey(const Budget &budget) {
    return QStringList{budget.category.toCaseFolded(), budget.startDate.toString(Qt::ISODate),
                       budget.endDate.toString(Qt::ISODate)}
        .join(QChar(0x1F));
}
