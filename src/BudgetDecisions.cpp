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
    return countsAsSpending(expense) && expense.date >= budget.startDate &&
           expense.date <= budget.endDate &&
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
             expense.tags.join(QChar(0x1D)), expense.name, expense.note,
             QString::number(static_cast<int>(expense.paidWith))});
    if (const auto &plan = model.incomePlan()) {
        add({QStringLiteral("money"), plan->monthlyMoneyCents
                                          ? QString::number(*plan->monthlyMoneyCents)
                                          : QStringLiteral("none")});
        for (const FixedBill &bill : plan->bills)
            add({QStringLiteral("bill"), bill.name, QString::number(bill.amountCents),
                 bill.dueDay ? QString::number(*bill.dueDay) : QString()});
    }
    for (const CategoryRule &rule : model.rules())
        add({QStringLiteral("rule"), rule.matchText, rule.category});
    add({QStringLiteral("disabled"), model.disabledBuiltInRules().join(QChar(0x1D))});
    return parts.join(QChar(0x1E));
}

// "$700" or "$60.50": whole dollars drop their cents so a label fits its button.
QString shortMoney(const DecimalCents &cents) {
    QString text = formatMoney(cents);
    if (text.endsWith(QStringLiteral(".00"))) text.chop(3);
    return text;
}

BudgetDecision decisionOn(const BudgetModel &before, DecisionPrompt prompt,
                          const QString &savedMessage) {
    BudgetDecision decision;
    decision.prompt = std::move(prompt);
    decision.savedMessage = savedMessage;
    decision.askedOn = fingerprint(before);
    return decision;
}

QDate firstOfMonth(const QDate &day) { return QDate(day.year(), day.month(), 1); }

// A month's monthly money minus bills minus the budgets counted in it. Needs monthly money.
DecimalCents leftToBudgetIn(const BudgetModel &model, const QDate &month) {
    return *buildBudgetMonth(model, month.year(), month.month(), month).leftToBudgetCents;
}

struct WorstMonth {
    QDate month;
    DecimalCents leftToBudget;
};

// The month the budget touches with the least left to budget. A budget counts in full in
// each month, as on the Budgets tab. Needs monthly money in `model`.
WorstMonth worstMonth(const BudgetModel &model, const Budget &budget) {
    // The budgets counted in a month change only in a month where one starts or the month
    // after one ends, so those months (and the first) are the only ones to check. A budget
    // running for centuries stays a handful of checks.
    const QDate first = firstOfMonth(budget.startDate);
    QVector<QDate> months;  // after the first, which starts `worst` below
    for (const Budget &other : model.budgets()) {
        for (const QDate &month : {firstOfMonth(other.startDate),
                                   firstOfMonth(other.endDate).addMonths(1)}) {
            if (month > first && month <= budget.endDate) months.append(month);
        }
    }
    std::sort(months.begin(), months.end());
    months.erase(std::unique(months.begin(), months.end()), months.end());

    WorstMonth worst{first, leftToBudgetIn(model, first)};
    for (const QDate &month : months) {
        const DecimalCents left = leftToBudgetIn(model, month);
        if (left < worst.leftToBudget) worst = WorstMonth{month, left};
    }
    return worst;
}

// A category budget that takes its worst month further below zero left to budget.
std::optional<BudgetDecision> overMonthlyMoney(const BudgetModel &before, const BudgetModel &after,
                                               qsizetype index, const QString &savedMessage) {
    const auto &plan = after.incomePlan();
    if (!plan || !plan->monthlyMoneyCents) return std::nullopt;
    const Budget &budget = after.budgets().at(index);
    const WorstMonth worst = worstMonth(after, budget);
    // `before` has the same plan: only the budget changed.
    if (!worst.leftToBudget.isNegative() ||
        worst.leftToBudget >= worstMonth(before, budget).leftToBudget)
        return std::nullopt;

    const DecimalCents gap = DecimalCents() - worst.leftToBudget;
    DecisionPrompt prompt;
    prompt.title = QStringLiteral("This goes over your monthly money");
    prompt.beforeLabel = QStringLiteral("Left to budget");
    prompt.before = formatMoney(leftToBudgetIn(before, worst.month));
    prompt.after = formatMoney(worst.leftToBudget);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("%1 would be %2 more than your monthly money has room for.")
                        .arg(budget.category, shortMoney(gap));
    const DecimalCents fit = DecimalCents(budget.amountCents) - gap;
    // Below the budget's own amount, so a positive fit is a qint64.
    if (fit > DecimalCents()) prompt.fitAmount = plainDollars(fit.toString().toLongLong());
    prompt.leftLabel = QStringLiteral("Go back");
    prompt.rightLabel = QStringLiteral("Budget it anyway");

    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    if (fit <= DecimalCents())
        decision.leftMessage = QStringLiteral("Your bills and other budgets already use all of "
                                              "your %1 monthly money.")
                                   .arg(shortMoney(DecimalCents(*plan->monthlyMoneyCents)));
    decision.right = after;
    return decision;
}

// A budget lowered below what has already been spent in it.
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
                        .arg(shortMoney(limit), budget.category,
                             formatMoney(spent - limit));
    prompt.leftLabel = QStringLiteral("Go back");
    prompt.rightLabel = QStringLiteral("Set %1 anyway").arg(shortMoney(limit));
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.right = after;
    return decision;
}

// A plan change that leaves today's month below zero left to budget, and lower than before.
std::optional<BudgetDecision> planNoLongerFits(const BudgetModel &before, const BudgetModel &after,
                                               const QString &savedMessage, const QDate &today) {
    const auto &plan = after.incomePlan();
    if (!plan || !plan->monthlyMoneyCents) return std::nullopt;
    const BudgetMonthSummary month = buildBudgetMonth(after, today.year(), today.month(), today);
    // With no category budgets this month there is nothing to go back and fit; bills above
    // the money already show as negative on the screens.
    if (month.assignedCents == 0) return std::nullopt;
    const DecimalCents left = *month.leftToBudgetCents;
    const std::optional<DecimalCents> leftBefore =
        buildBudgetMonth(before, today.year(), today.month(), today).leftToBudgetCents;
    if (!left.isNegative() || (leftBefore && left >= *leftBefore)) return std::nullopt;

    DecisionPrompt prompt;
    prompt.title = QStringLiteral("Your budgets no longer fit");
    prompt.beforeLabel = QStringLiteral("Left to budget");
    prompt.before = leftBefore ? formatMoney(*leftBefore) : QStringLiteral("Not set");
    prompt.after = formatMoney(left);
    prompt.afterIsNegative = true;
    prompt.reason = QStringLiteral("Your bills and %1 budgets come to %2 more than your %3 "
                                   "monthly money.")
                        .arg(month.firstDay.toString(QStringLiteral("MMMM")),
                             shortMoney(DecimalCents() - left),
                             shortMoney(DecimalCents(*plan->monthlyMoneyCents)));
    prompt.leftLabel = QStringLiteral("Go back");
    prompt.rightLabel = QStringLiteral("Save anyway");
    BudgetDecision decision = decisionOn(before, std::move(prompt), savedMessage);
    decision.right = after;
    return decision;
}

// An expense taking a category over: the budget raised to cover what is spent, rounded up to
// whole cents. Nothing when the raise does not fit.
std::optional<BudgetModel> raisedToCover(BudgetModel model, qsizetype budgetIndex,
                                         const DecimalCents &spent) {
    QString cents = spent.toString();
    const qsizetype point = cents.indexOf(QLatin1Char('.'));
    if (point >= 0) cents.truncate(point);
    bool ok = false;
    const qint64 whole = cents.toLongLong(&ok);
    if (!ok || (point >= 0 && whole == std::numeric_limits<qint64>::max())) return std::nullopt;
    const qint64 amount = whole + (point >= 0 ? 1 : 0);
    if (!model.updateBudgetAmount(budgetIndex, amount)) return std::nullopt;
    return model;
}
}  // namespace

std::optional<BudgetDecision> decideBudgetChange(const BudgetModel &before,
                                                 const BudgetModel &after, qsizetype index,
                                                 const QString &savedMessage) {
    if (auto decision = belowSpent(before, after, index, savedMessage)) return decision;
    return overMonthlyMoney(before, after, index, savedMessage);
}

std::optional<BudgetDecision> decidePlanChange(const BudgetModel &before, const BudgetModel &after,
                                               const QString &savedMessage, const QDate &today) {
    return planNoLongerFits(before, after, savedMessage, today);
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
                        .arg(budget.category, formatMoney(over), shortMoney(limit));
    prompt.leftLabel = QStringLiteral("Leave it over");
    prompt.rightLabel = QStringLiteral("Raise %1").arg(budget.category);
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
