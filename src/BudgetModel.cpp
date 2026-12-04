#include "BudgetModel.h"
#include "CategoryRules.h"
#include "DiningPresets.h"
#include "ExpenseTagRules.h"

#include <QRegularExpression>

#include <limits>

namespace {
// Plain decimal dollars only: no currency sign, grouping, exponent or leading '+'.
bool isDecimalDollars(const QString &text) {
    static const QRegularExpression decimalDollars(QStringLiteral("^-?[0-9]+(?:[.][0-9]+)?$"));
    return decimalDollars.match(text).hasMatch();
}

const QString kWholeCentsMessage = QStringLiteral("Dining points use whole cents, like 12.50.");

bool isWholeCents(const DecimalCents &cents) { return !cents.toString().contains(QLatin1Char('.')); }

// Same category (trimmed, any case) on at least one shared day; both end dates count.
bool overlaps(const Budget &a, const Budget &b) {
    return a.category.trimmed().compare(b.category.trimmed(), Qt::CaseInsensitive) == 0 &&
           a.startDate <= b.endDate && b.startDate <= a.endDate;
}

QString overlapMessage() {
    return QStringLiteral("A budget for this category already covers some of those dates.");
}

Budget withTrimmedCategory(Budget budget) {
    budget.category = budget.category.trimmed();
    return budget;
}

// The rule as it is stored (match text simplified, category as ruleCategories() spells it),
// or nothing with the reason in *error. skipIndex is the rule being replaced, if any.
std::optional<CategoryRule> checkedRule(const CategoryRule &rule,
                                        const QVector<CategoryRule> &existing, qsizetype skipIndex,
                                        QString *error) {
    auto reject = [error](const QString &message) -> std::optional<CategoryRule> {
        if (error) *error = message;
        return std::nullopt;
    };
    const QString matchText = rule.matchText.simplified();
    if (matchText.size() < minRuleMatchLength)
        return reject(QStringLiteral("A rule needs at least %1 characters to match.")
                          .arg(minRuleMatchLength));
    if (matchText.size() > maxRuleMatchLength)
        return reject(QStringLiteral("A rule can match at most %1 characters.")
                          .arg(maxRuleMatchLength));
    const QString wanted = rule.category.trimmed();
    QString category;
    for (const QString &candidate : ruleCategories())
        if (candidate.compare(wanted, Qt::CaseInsensitive) == 0) category = candidate;
    if (category.isEmpty()) return reject(QStringLiteral("Choose a category for the rule."));
    for (qsizetype i = 0; i < existing.size(); ++i) {
        if (i != skipIndex &&
            normalizedRuleText(existing.at(i).matchText) == normalizedRuleText(matchText))
            return reject(QStringLiteral("A rule for %1 already exists.").arg(matchText));
    }
    return CategoryRule{matchText, category};
}
}

double Budget::amountPerDay() const {
    const qint64 days = startDate.daysTo(endDate) + 1;
    return days > 0 ? static_cast<double>(amountCents) / 100.0 / days : 0.0;
}

bool BudgetModel::checkBudget(const Budget &budget, qint64 otherBudgetsCents, QString *error) {
    auto reject = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (budget.amountCents < 0)
        return reject(QStringLiteral("Budget amount cannot be negative."));
    if (!budget.startDate.isValid() || !budget.endDate.isValid())
        return reject(QStringLiteral("Choose valid start and end dates."));
    if (budget.endDate < budget.startDate)
        return reject(QStringLiteral("End date cannot be before start date."));
    if (budget.category.trimmed().isEmpty())
        return reject(QStringLiteral("Choose a category."));
    if (budget.amountCents > std::numeric_limits<qint64>::max() - otherBudgetsCents)
        return reject(QStringLiteral("Total budget is too large."));
    return true;
}

bool BudgetModel::addBudget(const Budget &budget, QString *error, qsizetype *conflictIndex) {
    if (conflictIndex) *conflictIndex = -1;
    if (!checkBudget(budget, totalCents(), error)) return false;
    // Checked last, so a budget that breaks an earlier rule keeps that rule's message.
    for (qsizetype i = 0; i < budgets_.size(); ++i) {
        if (!overlaps(budget, budgets_.at(i))) continue;
        if (error) *error = overlapMessage();
        if (conflictIndex) *conflictIndex = i;
        return false;
    }

    budgets_.append(withTrimmedCategory(budget));
    if (error) error->clear();
    return true;
}

bool BudgetModel::replaceBudget(qsizetype index, const Budget &budget, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to update.");
        return false;
    }
    const Budget &old = budgets_.at(index);
    if (!checkBudget(budget, totalCents() - old.amountCents, error)) return false;
    // Only a new conflict counts, so a file saved with duplicates can still be updated.
    for (qsizetype j = 0; j < budgets_.size(); ++j) {
        if (j == index) continue;
        if (overlaps(budget, budgets_.at(j)) && !overlaps(old, budgets_.at(j))) {
            if (error) *error = overlapMessage();
            return false;
        }
    }

    budgets_[index] = withTrimmedCategory(budget);
    if (error) error->clear();
    return true;
}

bool BudgetModel::restoreBudget(const Budget &budget, QString *error) {
    if (!checkBudget(budget, totalCents(), error)) return false;
    budgets_.append(withTrimmedCategory(budget));
    if (error) error->clear();
    return true;
}

qint64 BudgetModel::totalCents() const {
    qint64 sum = 0;
    for (const Budget &budget : budgets_) sum += budget.amountCents;
    return sum;
}

bool BudgetModel::updateBudgetAmount(qsizetype index, qint64 amountCents, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to update.");
        return false;
    }
    Budget updated = budgets_.at(index);
    updated.amountCents = amountCents;
    if (!checkBudget(updated, totalCents() - budgets_.at(index).amountCents, error)) return false;

    budgets_[index].amountCents = amountCents;
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeBudget(qsizetype index, QString *error) {
    if (index < 0 || index >= budgets_.size()) {
        if (error) *error = QStringLiteral("Choose a budget to delete.");
        return false;
    }
    budgets_.remove(index);
    if (error) error->clear();
    return true;
}

std::optional<qint64> BudgetModel::parseBudgetAmount(const QString &amountDollars, QString *error) {
    return parseWholeCents(amountDollars, QStringLiteral("Budget amount"), error);
}

std::optional<qint64> BudgetModel::parseWholeCents(const QString &amountDollars,
                                                   const QString &label, QString *error) {
    auto reject = [error](const QString &message) -> std::optional<qint64> {
        if (error) *error = message;
        return std::nullopt;
    };
    const QString text = amountDollars.trimmed();
    if (text.isEmpty()) return reject(QStringLiteral("%1 is required.").arg(label));
    if (!isDecimalDollars(text))
        return reject(QStringLiteral("Enter a decimal dollar amount such as 12.99."));

    // Validated decimal text always parses; value() only guards that invariant.
    const QString cents = DecimalCents::fromDollars(text).value().toString();
    // Judged on the normalized value, so "12.340" is whole cents and "12.345" is not.
    if (cents.contains(QLatin1Char('.')))
        return reject(QStringLiteral("%1 must be in whole cents.").arg(label));
    bool ok = false;
    const qint64 parsed = cents.toLongLong(&ok);
    if (!ok) {
        return reject(cents.startsWith(QLatin1Char('-'))
                          ? QStringLiteral("%1 cannot be negative.").arg(label)
                          : QStringLiteral("%1 is too large.").arg(label));
    }
    if (error) error->clear();
    return parsed;
}

qint64 IncomePlan::billsCents() const {
    qint64 total = 0;
    for (const FixedBill &bill : bills) total += bill.amountCents;
    return total;
}

QDate nextDueDate(int dueDay, const QDate &today) {
    const auto inMonth = [dueDay](const QDate &anyDayOfMonth) {
        return QDate(anyDayOfMonth.year(), anyDayOfMonth.month(),
                     qMin(dueDay, anyDayOfMonth.daysInMonth()));
    };
    const QDate thisMonth = inMonth(today);
    return thisMonth >= today ? thisMonth : inMonth(today.addMonths(1));
}

bool BudgetModel::setIncomePlan(const IncomePlan &plan, QString *error) {
    auto reject = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    if (plan.monthlyMoneyCents && *plan.monthlyMoneyCents < 0)
        return reject(QStringLiteral("Monthly money cannot be negative."));
    IncomePlan cleaned{plan.monthlyMoneyCents, {}};
    qint64 total = 0;
    for (const FixedBill &bill : plan.bills) {
        const QString name = bill.name.trimmed();
        if (name.isEmpty()) return reject(QStringLiteral("Give each bill a name."));
        if (bill.amountCents < 0)
            return reject(QStringLiteral("%1 cannot be negative.").arg(name));
        if (bill.dueDay && (*bill.dueDay < 1 || *bill.dueDay > 31))
            return reject(QStringLiteral("%1's due day must be from 1 to 31.").arg(name));
        if (bill.amountCents > std::numeric_limits<qint64>::max() - total)
            return reject(QStringLiteral("Fixed bills add up to too much."));
        total += bill.amountCents;
        cleaned.bills.append({name, bill.amountCents, bill.dueDay});
    }
    incomePlan_ = cleaned;
    if (error) error->clear();
    return true;
}

bool BudgetModel::setPeriodPlan(const BudgetPeriodPlan &plan, QString *error) {
    auto reject = [error](const QString &message) {
        if (error) *error = message;
        return false;
    };
    constexpr qint64 kLongestCustomDays = 366;
    if (plan.quarterMoneyCents && *plan.quarterMoneyCents < 0)
        return reject(QStringLiteral("Quarter money cannot be negative."));
    // An invalid QDate is also null, so a bad date reads as a missing one here.
    if (plan.customStart.isValid() != plan.customEnd.isValid())
        return reject(QStringLiteral("Give both a valid start date and a valid end date."));
    if (plan.customStart.isValid()) {
        if (plan.customEnd < plan.customStart)
            return reject(QStringLiteral("The end date cannot be before the start date."));
        if (plan.customStart.daysTo(plan.customEnd) + 1 > kLongestCustomDays)
            return reject(QStringLiteral("Your dates can span at most %1 days.").arg(kLongestCustomDays));
    }
    periodPlan_ = plan;
    if (error) error->clear();
    return true;
}

bool BudgetModel::addExpense(const QString &amountDollars, QString *error) {
    return addExpense(amountDollars, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(const char *amountDollars, QString *error) {
    return addExpense(amountDollars, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(std::nullptr_t, QString *error) {
    return addExpense(nullptr, QDate::currentDate(), error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date, QString *error) {
    return addExpense(amountDollars, date, QString(), error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date,
                             const QString &category, QString *error) {
    return addExpense(amountDollars, date, category, {}, error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date,
                             const QString &category, const QStringList &tags, QString *error) {
    return addExpense(amountDollars, date, category, tags, QString(), QString(), error);
}

bool BudgetModel::addExpense(const QString &amountDollars, const QDate &date,
                             const QString &category, const QStringList &tags,
                             const QString &name, const QString &note, QString *error) {
    return writeExpense(expenses_.size(), amountDollars, date, category, tags, name, note, error);
}

bool BudgetModel::replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                                 const QString &category, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to edit.");
        return false;
    }
    return replaceExpense(index, amountDollars, date, category, expenses_.at(index).tags, error);
}

bool BudgetModel::replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                                 const QString &category, const QStringList &tags, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to edit.");
        return false;
    }
    const Expense &current = expenses_.at(index);
    return writeExpense(index, amountDollars, date, category, tags, current.name, current.note,
                        error);
}

bool BudgetModel::replaceExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                                 const QString &category, const QStringList &tags,
                                 const QString &name, const QString &note, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to edit.");
        return false;
    }
    return writeExpense(index, amountDollars, date, category, tags, name, note, error);
}

bool BudgetModel::addExpense(const char *amountDollars, const QDate &date, QString *error) {
    if (!amountDollars) return addExpense(nullptr, date, error);
    return addExpense(QString::fromUtf8(amountDollars), date, error);
}

bool BudgetModel::addExpense(std::nullptr_t, const QDate &, QString *error) {
    if (error) *error = QStringLiteral("Expense amount is required.");
    return false;
}

bool BudgetModel::writeExpense(qsizetype index, const QString &amountDollars, const QDate &date,
                               const QString &category, const QStringList &tags,
                               const QString &name, const QString &note, QString *error) {
    const QString text = amountDollars.trimmed();
    if (text.isEmpty()) {
        if (error) *error = QStringLiteral("Expense amount is required.");
        return false;
    }
    if (!isDecimalDollars(text)) {
        if (error) *error = QStringLiteral("Enter a decimal dollar amount such as 12.99.");
        return false;
    }
    const auto cents = DecimalCents::fromDollars(text);
    if (!cents) {
        if (error) *error = QStringLiteral("Expense amount cannot be represented.");
        return false;
    }
    if (cents->isNegative()) {
        if (error) *error = QStringLiteral("Expense amount cannot be negative.");
        return false;
    }
    const bool append = index == expenses_.size();
    const ExpensePayment paidWith = append ? ExpensePayment::Card : expenses_.at(index).paidWith;
    if (paidWith != ExpensePayment::Card && !isWholeCents(*cents)) {
        if (error) *error = kWholeCentsMessage;
        return false;
    }
    const bool counts = paidWith == ExpensePayment::Card;
    const DecimalCents otherSpending =
        append || !countsAsSpending(expenses_.at(index))
            ? spendingCents_
            : spendingCents_ - expenses_.at(index).amountCents;
    const DecimalCents updatedSpending = counts ? otherSpending + *cents : otherSpending;
    if (DecimalCents(std::numeric_limits<qint64>::max()) < updatedSpending) {
        if (error) *error = QStringLiteral("Total spending is too large.");
        return false;
    }
    // Checked after the amount rules, so a bad amount is always reported first.
    if (!date.isValid()) {
        if (error) *error = QStringLiteral("Choose a valid expense date.");
        return false;
    }

    QStringList normalizedTags;
    for (const QString &tag : tags) {
        const QString normalized = tag.trimmed();
        if (normalized.isEmpty()) continue;
        if (normalized.size() > ExpenseTagRules::maxLength) {
            if (error) *error = QStringLiteral("A tag cannot be longer than 16 characters.");
            return false;
        }
        if (!normalizedTags.contains(normalized, Qt::CaseInsensitive))
            normalizedTags.append(normalized);
    }
    const QString trimmedName = name.trimmed();
    if (trimmedName.size() > maxExpenseNameLength) {
        if (error) *error = QStringLiteral("A name cannot be longer than 60 characters.");
        return false;
    }
    const QString trimmedNote = note.trimmed();
    if (trimmedNote.size() > maxExpenseNoteLength) {
        if (error) *error = QStringLiteral("A note cannot be longer than 500 characters.");
        return false;
    }
    Expense expense{*cents,      date,        category.trimmed(), normalizedTags,
                    trimmedName, trimmedNote, paidWith};
    if (append) expenses_.append(expense);
    else expenses_[index] = expense;
    spendingCents_ = updatedSpending;
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeExpense(qsizetype index, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to delete.");
        return false;
    }
    if (countsAsSpending(expenses_.at(index)))
        spendingCents_ = spendingCents_ - expenses_.at(index).amountCents;
    expenses_.remove(index);
    if (error) error->clear();
    return true;
}

bool countsAsSpending(const Expense &expense) { return expense.paidWith == ExpensePayment::Card; }

QVector<qsizetype> diningTopUpLinks(const QVector<DiningEntry> &entries,
                                    const QVector<Expense> &expenses, const QString &category) {
    QVector<qsizetype> links(entries.size(), -1);
    QVector<bool> taken(expenses.size(), false);
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const DiningEntry &entry = entries.at(i);
        if (entry.kind != DiningEntryKind::DiningPlusTopUp) continue;
        for (qsizetype j = 0; j < expenses.size(); ++j) {
            const Expense &expense = expenses.at(j);
            if (!taken.at(j) && countsAsSpending(expense) && expense.name == kDiningPlusExpenseName &&
                expense.category == category && expense.date == entry.date &&
                expense.amountCents == DecimalCents(entry.cents)) {
                links[i] = j;
                taken[j] = true;
                break;
            }
        }
    }
    return links;
}

ExpensePayment expensePaymentFor(const QString &category, bool diningPlus) {
    if (category.trimmed() != kDiningPointsCategory) return ExpensePayment::Card;
    return diningPlus ? ExpensePayment::DiningPlus : ExpensePayment::DiningPoints;
}

int spendingPercent(const DecimalCents &spent, qint64 limitCents) {
    if (spent == 0) return 0;
    if (spent >= DecimalCents(limitCents)) return 100;
    // Only the progress bar uses an approximation. Amounts and overspending stay exact.
    return qMin(99, static_cast<int>(100.0 * spent.toString().toDouble() / limitCents));
}

double spentShare(const DecimalCents &spent, qint64 limitCents) {
    if (limitCents <= 0) return 0;
    return std::min(1.0, spent.toString().toDouble() / limitCents);
}

bool BudgetModel::setExpensePayment(qsizetype index, ExpensePayment paidWith, QString *error) {
    if (index < 0 || index >= expenses_.size()) {
        if (error) *error = QStringLiteral("Choose an expense to edit.");
        return false;
    }
    Expense &expense = expenses_[index];
    if (paidWith != ExpensePayment::Card && !isWholeCents(expense.amountCents)) {
        if (error) *error = kWholeCentsMessage;
        return false;
    }
    const bool countedBefore = countsAsSpending(expense);
    expense.paidWith = paidWith;
    if (countedBefore && !countsAsSpending(expense))
        spendingCents_ = spendingCents_ - expense.amountCents;
    else if (!countedBefore && countsAsSpending(expense))
        spendingCents_ = spendingCents_ + expense.amountCents;
    if (error) error->clear();
    return true;
}

DecimalCents BudgetModel::remainingBudgetCents() const {
    return DecimalCents(totalCents()) - spendingCents_;
}

bool BudgetModel::addRule(const CategoryRule &rule, QString *error) {
    const auto checked = checkedRule(rule, rules_, -1, error);
    if (!checked) return false;
    rules_.append(*checked);
    if (error) error->clear();
    return true;
}

bool BudgetModel::updateRule(qsizetype index, const CategoryRule &rule, QString *error) {
    if (index < 0 || index >= rules_.size()) {
        if (error) *error = QStringLiteral("Choose a rule.");
        return false;
    }
    const auto checked = checkedRule(rule, rules_, index, error);
    if (!checked) return false;
    rules_[index] = *checked;
    if (error) error->clear();
    return true;
}

bool BudgetModel::moveRule(qsizetype from, qsizetype to, QString *error) {
    if (from < 0 || from >= rules_.size() || to < 0 || to >= rules_.size()) {
        if (error) *error = QStringLiteral("Choose a rule.");
        return false;
    }
    rules_.move(from, to);
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeRule(qsizetype index, QString *error) {
    if (index < 0 || index >= rules_.size()) {
        if (error) *error = QStringLiteral("Choose a rule.");
        return false;
    }
    rules_.remove(index);
    if (error) error->clear();
    return true;
}

bool BudgetModel::setBuiltInRuleEnabled(const QString &matchText, bool enabled, QString *error) {
    QString spelled;
    for (const CategoryRule &rule : builtInCategoryRules())
        if (normalizedRuleText(rule.matchText) == normalizedRuleText(matchText))
            spelled = rule.matchText;
    if (spelled.isEmpty()) {
        if (error) *error = QStringLiteral("Choose a rule.");
        return false;
    }
    disabledBuiltInRules_.removeAll(spelled);
    if (!enabled) disabledBuiltInRules_.append(spelled);
    if (error) error->clear();
    return true;
}

namespace {
// The quarter as it is stored (name trimmed), or nothing with the reason in *error.
// skipIndex is the quarter being replaced, if any.
std::optional<DiningQuarter> checkedQuarter(const DiningQuarter &q,
                                            const QVector<DiningQuarter> &existing,
                                            qsizetype skipIndex, QString *error) {
    auto reject = [error](const QString &message) -> std::optional<DiningQuarter> {
        if (error) *error = message;
        return std::nullopt;
    };
    DiningQuarter quarter = q;
    quarter.name = q.name.trimmed();
    if (quarter.name.isEmpty()) return reject(QStringLiteral("Name the quarter."));
    if (quarter.name.size() > maxDiningQuarterNameLength)
        return reject(QStringLiteral("A quarter name can be at most %1 characters.")
                          .arg(maxDiningQuarterNameLength));
    bool knownPlan = quarter.plan == QStringLiteral("Custom");
    for (const DiningPlanPreset &preset : diningPlanPresets())
        knownPlan = knownPlan || preset.plan == quarter.plan;
    if (!knownPlan) return reject(QStringLiteral("Choose a meal plan."));
    if (!quarter.start.isValid() || !quarter.end.isValid())
        return reject(QStringLiteral("Choose the quarter's first and last day."));
    if (quarter.end < quarter.start)
        return reject(QStringLiteral("The quarter's last day must be on or after its first day."));
    if (quarter.startingCents < 0 || quarter.carriedCents < 0 || quarter.setAsideCents < 0)
        return reject(QStringLiteral("Points cannot be negative."));
    if (quarter.carriedCents > kDiningCarryCapCents)
        return reject(QStringLiteral("At most %1 points carry over.")
                          .arg(kDiningCarryCapCents / 100));
    if (quarter.setAsideCents > quarter.startingCents + quarter.carriedCents)
        return reject(QStringLiteral("You can't keep back more points than the quarter has."));
    for (qsizetype i = 0; i < existing.size(); ++i) {
        const DiningQuarter &other = existing.at(i);
        if (i != skipIndex && quarter.start <= other.end && other.start <= quarter.end)
            return reject(QStringLiteral("Those dates overlap %1.").arg(other.name));
    }
    return quarter;
}

// The entry as it is stored (place trimmed), or nothing with the reason in *error.
std::optional<DiningEntry> checkedEntry(const DiningEntry &e, QString *error) {
    auto reject = [error](const QString &message) -> std::optional<DiningEntry> {
        if (error) *error = message;
        return std::nullopt;
    };
    if (e.kind == DiningEntryKind::Purchase || e.kind == DiningEntryKind::BalanceUpdate)
        return reject(QStringLiteral("Log points purchases as expenses paid with Dining points."));
    DiningEntry entry = e;
    entry.place = e.place.trimmed();
    if (!entry.date.isValid()) return reject(QStringLiteral("Choose a date."));
    // An adjustment is a signed change and may be 0; a top-up of 0 or less changes nothing.
    if (entry.kind == DiningEntryKind::DiningPlusTopUp && entry.cents <= 0)
        return reject(entry.cents < 0 ? QStringLiteral("The amount cannot be negative.")
                                      : QStringLiteral("Enter an amount above 0."));
    if (entry.kind == DiningEntryKind::DiningPlusTopUp && entry.wallet != DiningWallet::DiningPlus)
        return reject(QStringLiteral("Money can only be added to Dining Plus."));
    if (entry.place.size() > maxDiningPlaceLength)
        return reject(QStringLiteral("A place can be at most %1 characters.")
                          .arg(maxDiningPlaceLength));
    return entry;
}
}  // namespace

bool BudgetModel::addDiningQuarter(const DiningQuarter &q, QString *error) {
    const auto checked = checkedQuarter(q, diningQuarters_, -1, error);
    if (!checked) return false;
    diningQuarters_.append(*checked);
    if (error) error->clear();
    return true;
}

bool BudgetModel::updateDiningQuarter(qsizetype index, const DiningQuarter &q, QString *error) {
    if (index < 0 || index >= diningQuarters_.size()) {
        if (error) *error = QStringLiteral("Choose a quarter.");
        return false;
    }
    const auto checked = checkedQuarter(q, diningQuarters_, index, error);
    if (!checked) return false;
    diningQuarters_[index] = *checked;
    if (error) error->clear();
    return true;
}

bool BudgetModel::addDiningEntry(const DiningEntry &e, QString *error) {
    const auto checked = checkedEntry(e, error);
    if (!checked) return false;
    diningEntries_.append(*checked);
    if (error) error->clear();
    return true;
}

bool BudgetModel::replaceDiningEntry(qsizetype index, const DiningEntry &e, QString *error) {
    if (index < 0 || index >= diningEntries_.size()) {
        if (error) *error = QStringLiteral("Choose a dining entry.");
        return false;
    }
    const auto checked = checkedEntry(e, error);
    if (!checked) return false;
    diningEntries_[index] = *checked;
    if (error) error->clear();
    return true;
}

QVector<DiningEntry> BudgetModel::diningLedger() const {
    QVector<DiningEntry> ledger = diningEntries_;
    for (const Expense &expense : expenses_) {
        if (countsAsSpending(expense)) continue;
        const DiningWallet wallet = expense.paidWith == ExpensePayment::DiningPlus
                                        ? DiningWallet::DiningPlus
                                        : DiningWallet::Resident;
        // Prepaid amounts are whole cents (setExpensePayment and writeExpense refuse others).
        ledger.append(DiningEntry{wallet, DiningEntryKind::Purchase, expense.date,
                                  expense.amountCents.toString().toLongLong(), expense.name});
    }
    return ledger;
}

QVector<qsizetype> BudgetModel::topUpLinks() const {
    return diningTopUpLinks(diningEntries_, expenses_, kDiningPointsCategory);
}

QVector<qsizetype> BudgetModel::prepaidExpenseIndices() const {
    QVector<qsizetype> indices;
    for (qsizetype i = 0; i < expenses_.size(); ++i)
        if (!countsAsSpending(expenses_.at(i))) indices.append(i);
    return indices;
}

bool BudgetModel::removeDiningEntry(qsizetype index, QString *error) {
    if (index < 0 || index >= diningEntries_.size()) {
        if (error) *error = QStringLiteral("Choose a dining entry.");
        return false;
    }
    diningEntries_.remove(index);
    if (error) error->clear();
    return true;
}

namespace {
// The subscription as it is stored (name and category trimmed), or nothing with the reason in
// *error. skipIndex is the subscription being replaced, if any.
std::optional<Subscription> checkedSubscription(const Subscription &s,
                                                const QVector<Subscription> &existing,
                                                qsizetype skipIndex, QString *error) {
    auto reject = [error](const QString &message) -> std::optional<Subscription> {
        if (error) *error = message;
        return std::nullopt;
    };
    Subscription subscription = s;
    subscription.name = s.name.trimmed();
    subscription.category = s.category.trimmed();
    if (subscription.name.isEmpty()) return reject(QStringLiteral("Give the subscription a name."));
    if (subscription.name.size() > maxSubscriptionNameLength)
        return reject(QStringLiteral("A name cannot be longer than %1 characters.")
                          .arg(maxSubscriptionNameLength));
    if (subscription.amountCents <= 0)
        return reject(QStringLiteral("Enter an amount more than $0.00."));
    if (subscription.billingDay < 1 || subscription.billingDay > 31)
        return reject(QStringLiteral("Pick a day from 1 to 31."));
    // Every stored amount is positive and they already fit together, so this sum cannot overflow.
    qint64 otherCents = 0;
    for (qsizetype i = 0; i < existing.size(); ++i) {
        if (i == skipIndex) continue;
        const Subscription &other = existing.at(i);
        if (other.name.compare(subscription.name, Qt::CaseInsensitive) == 0)
            return reject(QStringLiteral("You already have a subscription called %1.")
                              .arg(subscription.name));
        otherCents += other.amountCents;
    }
    if (!subscription.lastChargedMonth.isValid() || subscription.lastChargedMonth.day() != 1)
        return reject(QStringLiteral("A subscription's last charged month is not valid."));
    if (subscription.amountCents > std::numeric_limits<qint64>::max() - otherCents)
        return reject(QStringLiteral("Subscriptions add up to too much."));
    return subscription;
}
}  // namespace

bool BudgetModel::addSubscription(const Subscription &s, QString *error) {
    const auto checked = checkedSubscription(s, subscriptions_, -1, error);
    if (!checked) return false;
    subscriptions_.append(*checked);
    if (error) error->clear();
    return true;
}

bool BudgetModel::replaceSubscription(qsizetype index, const Subscription &s, QString *error) {
    if (index < 0 || index >= subscriptions_.size()) {
        if (error) *error = QStringLiteral("Choose a subscription.");
        return false;
    }
    const auto checked = checkedSubscription(s, subscriptions_, index, error);
    if (!checked) return false;
    subscriptions_[index] = *checked;
    if (error) error->clear();
    return true;
}

bool BudgetModel::removeSubscription(qsizetype index, QString *error) {
    if (index < 0 || index >= subscriptions_.size()) {
        if (error) *error = QStringLiteral("Choose a subscription.");
        return false;
    }
    subscriptions_.remove(index);
    if (error) error->clear();
    return true;
}

bool BudgetModel::chargeSubscription(qsizetype index, QString *error) {
    if (index < 0 || index >= subscriptions_.size()) {
        if (error) *error = QStringLiteral("Choose a subscription.");
        return false;
    }
    Subscription &s = subscriptions_[index];
    if (!writeExpense(expenses_.size(), DecimalCents(s.amountCents).toDollarsString(),
                      nextSubscriptionCharge(s), s.category, {}, s.name, QString(), error))
        return false;
    s.lastChargedMonth = s.lastChargedMonth.addMonths(1);
    return true;
}

std::optional<int> BudgetModel::chargeDueSubscription(qsizetype index, const QDate &today,
                                                      QString *error) {
    int added = 0;
    while (nextSubscriptionCharge(subscriptions_.at(index)) <= today) {
        if (!chargeSubscription(index, error)) return std::nullopt;
        ++added;
    }
    return added;
}

std::optional<int> BudgetModel::chargeDueSubscriptions(const QDate &today, QString *error) {
    int added = 0;
    for (qsizetype i = 0; i < subscriptions_.size(); ++i) {
        const std::optional<int> charged = chargeDueSubscription(i, today, error);
        if (!charged) return std::nullopt;
        added += *charged;
    }
    return added;
}

qint64 BudgetModel::subscriptionsMonthlyCents() const {
    qint64 total = 0;
    for (const Subscription &s : subscriptions_) total += s.amountCents;
    return total;
}
