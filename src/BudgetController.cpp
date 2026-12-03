#include "BudgetController.h"

#include "BudgetDecisions.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "CategoryRules.h"
#include "DecimalCents.h"
#include "ExpenseAmountFilter.h"
#include "SpendingReport.h"

#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>

static_assert(kExpenseNameMaxLength == maxExpenseNameLength,
              "the expense name field must allow exactly what the Model accepts");

namespace {
QString formatDate(const QDate &date) {
    return date.toString(QStringLiteral("MMM d, yyyy"));
}

QString shortPeriod(const QDate &start, const QDate &end) {
    if (start.year() != end.year())
        return QStringLiteral("%1 to %2").arg(formatDate(start), formatDate(end));

    const QString startLabel = start.toString(QStringLiteral("MMM d"));
    const QString endLabel = end.toString(start.month() == end.month()
                                             ? QStringLiteral("d") : QStringLiteral("MMM d"));
    return QStringLiteral("%1–%2").arg(startLabel, endLabel);
}

int scaledBarPercent(const DecimalCents &total, const DecimalCents &largest) {
    if (total == 0) return 0;
    if (total == largest) return 100;
    const double share = total.toString().toDouble() / largest.toString().toDouble();
    return std::isfinite(share) ? qBound(1, static_cast<int>(100.0 * share), 99) : 1;
}

// A chart's top tick and its half, rounded to 1, 2, 2.5, or 5 times a power of ten so the
// tallest bar sits in the upper half.
struct ChartScale {
    double top = 0;
    QString topTick;
    QString middleTick;
};

ChartScale chartScale(double peakDollars, const QLocale &currency) {
    const double half = qMax(0.01, peakDollars / 2.0);
    const double unit = std::pow(10.0, std::floor(std::log10(half)));
    const std::array<double, 5> steps{unit, 2 * unit, 2.5 * unit, 5 * unit, 10 * unit};
    const auto step = std::lower_bound(steps.begin(), steps.end(), half);
    const double midpoint = step == steps.end() ? steps.back() : *step;
    const auto tick = [&currency](double dollars) {
        // A 2.5-cent tick needs three decimal places. Trim zeros for larger ticks.
        QString label = currency.toCurrencyString(dollars, QStringLiteral("$"), 3);
        while (label.endsWith(QLatin1Char('0'))) label.chop(1);
        if (label.endsWith(QLatin1Char('.'))) label.chop(1);
        return label;
    };
    return {2 * midpoint, tick(2 * midpoint), tick(midpoint)};
}

WeeklySpending summarizeWeeklySpending(const QVector<Expense> &expenses, const QDate &today,
                                       const QLocale &currency) {
    constexpr int daysInWeek = 7;
    constexpr int dayCount = WeeklySpending::weekCount * daysInWeek;
    const QDate firstDay = today.addDays(1 - dayCount);
    std::array<DecimalCents, WeeklySpending::weekCount> totals;
    DecimalCents total;
    for (const Expense &expense : expenses) {
        const qint64 day = firstDay.daysTo(expense.date);
        if (day < 0 || day >= dayCount) continue;
        auto &week = totals.at(day / daysInWeek);
        week = week + expense.amountCents;
        total = total + expense.amountCents;
    }

    WeeklySpending chart;
    chart.period = shortPeriod(firstDay, today);
    chart.total = formatMoney(total);
    chart.hasSpending = total != 0;

    // Only the grid and bar heights use approximate values. Currency labels stay exact.
    const auto peak = std::max_element(totals.cbegin(), totals.cend());
    const ChartScale scale = chartScale(peak->toDollarsString().toDouble(), currency);
    const double ceiling = scale.top;
    chart.middleTick = scale.middleTick;
    chart.topTick = scale.topTick;

    for (int index = 0; index < WeeklySpending::weekCount; ++index) {
        const QDate start = firstDay.addDays(index * daysInWeek);
        const auto &amount = totals.at(index);
        chart.weeks.at(index) = {
            start.toString(QStringLiteral("MMM d")),
            QStringLiteral("%1 to %2").arg(formatDate(start), formatDate(start.addDays(daysInWeek - 1))),
            formatMoney(amount),
            qMin(1.0, amount.toDollarsString().toDouble() / ceiling),
        };
    }
    return chart;
}

QString formatPeriod(const Budget &budget) {
    return formatDate(budget.startDate) + QStringLiteral(" to ") + formatDate(budget.endDate);
}

ExpenseRow formatExpense(const Expense &expense) {
    return {formatDate(expense.date), formatMoney(expense.amountCents),
            expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category,
            expense.tags, expense.date, expense.amountCents.toDollarsString(), expense.name};
}

int spendingPercent(const DecimalCents &spent, qint64 limit) {
    if (spent == 0) return 0;
    if (spent >= DecimalCents(limit)) return 100;
    // Only the progress bar uses an approximation. Amounts and overspending stay exact.
    return qMin(99, static_cast<int>(100.0 * spent.toString().toDouble() / limit));
}

QString csvCategory(QString category) {
    const QString value = category.trimmed();
    // Keep spreadsheet apps from interpreting a category as a formula.
    if (!value.isEmpty() && QStringLiteral("=+-@").contains(value.front()))
        category.prepend(QLatin1Char('\''));
    category.replace(QStringLiteral("\""), QStringLiteral("\"\""));
    return QLatin1Char('"') + category + QLatin1Char('"');
}

// Tags are joined with "; ". A backslash escapes any ';' or backslash inside a tag, so the cell can
// be split back into the same tags.
QString csvTags(const QStringList &tags) {
    QStringList escaped;
    for (QString tag : tags) {
        tag.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        tag.replace(QLatin1Char(';'), QStringLiteral("\\;"));
        escaped.append(tag);
    }
    return escaped.isEmpty() ? QString() : csvCategory(escaped.join(QStringLiteral("; ")));
}

// A budget at or past this share of its amount is near its limit.
constexpr int kNearLimitPercent = 80;

QString perDay(qint64 cents) {
    return QStringLiteral("%1/day").arg(formatMoney(DecimalCents(cents)));
}

// How a budget stands against its matching spending, as view-ready text.
struct BudgetStanding {
    DecimalCents spent;
    QString spending;  // "$71.15 of $80.00 spent"
    QString balance;   // "$8.85 left" or "$4.00 over"
    bool overBudget;
    int percent;       // of the amount spent, capped at 100
    bool nearLimit;    // at least kNearLimitPercent spent but not over
};

BudgetStanding standingOf(const Budget &budget, const QVector<Expense> &expenses) {
    const DecimalCents spent = spentOn(budget, expenses);
    const DecimalCents limit(budget.amountCents);
    const bool overBudget = spent > limit;
    const DecimalCents balance = overBudget ? spent - limit : limit - spent;
    const int percent = spendingPercent(spent, budget.amountCents);
    return {spent,
            QStringLiteral("%1 of %2 spent").arg(formatMoney(spent), formatMoney(limit)),
            (overBudget ? QStringLiteral("%1 over") : QStringLiteral("%1 left"))
                .arg(formatMoney(balance)),
            overBudget, percent, !overBudget && percent >= kNearLimitPercent};
}

// What can be spent each day from today through the budget's last day, both included,
// without going over. Rounded down to whole cents so following it never overspends.
qint64 dailyAllowanceCents(const BudgetStanding &standing, const Budget &budget,
                           const QDate &today) {
    const DecimalCents left = DecimalCents(budget.amountCents) - standing.spent;
    const qint64 daysLeft = today.daysTo(budget.endDate) + 1;
    if (standing.overBudget || daysLeft <= 0) return 0;
    // The whole cents of a non-negative value; floor(floor(x) / n) equals floor(x / n).
    QString cents = left.toString();
    const qsizetype point = cents.indexOf(QLatin1Char('.'));
    if (point >= 0) cents.truncate(point);
    return cents.toLongLong() / daysLeft;
}
}

BudgetController::BudgetController(BudgetModel &model) : model_(model) {}

BudgetController::~BudgetController() = default;

void BudgetController::setDisplay(BudgetDisplay *display) {
    display_ = display;
    if (display_) display_->showScreen(screen());
}

void BudgetController::setStore(BudgetStore *store) { store_ = store; }

bool BudgetController::loadSaved() {
    // The pending indices point into the model this load replaces.
    pending_.reset();
    pendingDelete_.reset();
    pendingDecision_.reset();
    askedOverBudgets_.clear();
    if (!store_) return true;
    QString error;
    if (!store_->load(model_, &error)) {
        if (display_)
            display_->showMessage(QStringLiteral("Saved data could not be loaded: ") + error, true);
        return false;
    }
    if (display_) {
        display_->showScreen(screen());
    }
    return true;
}

bool BudgetController::exportCsv(const QString &path, QString *error) const {
    if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive) || QFileInfo(path).isSymLink()) {
        if (error) *error = QStringLiteral("Choose a CSV file that is not a link.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = file.errorString();
        return false;
    }

    QTextStream csv(&file);
    csv << "Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\r\n";
    for (const Budget &budget : model_.budgets()) {
        csv << "Budget," << csvCategory(budget.category) << ','
            << DecimalCents(budget.amountCents).toDollarsString() << ",,"
            << budget.startDate.toString(Qt::ISODate) << ','
            << budget.endDate.toString(Qt::ISODate) << ",\r\n";
    }
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        const QString category = expense.category.isEmpty() ? QStringLiteral("Uncategorized")
                                                           : expense.category;
        csv << "Expense," << csvCategory(category) << ',' << expense.amountCents.toDollarsString()
            << ',' << expense.date.toString(Qt::ISODate) << ",,,"
            << csvTags(expense.tags) << "\r\n";
    }
    csv.flush();
    if (csv.status() != QTextStream::Ok || !file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool BudgetController::deleteAllData(QString *error) {
    BudgetModel empty;
    if (store_ && !store_->save(empty, error)) return false;

    model_ = std::move(empty);
    pending_.reset();
    pendingDelete_.reset();
    pendingDecision_.reset();
    askedOverBudgets_.clear();
    if (display_) {
        display_->showScreen(screen());
        display_->showMessage(QString(), false);
    }
    if (error) error->clear();
    return true;
}

DailySpendingWeek BudgetController::dailySpending(const QDate &ending) const {
    const QDate first = ending.addDays(-6);
    DailySpendingWeek week;
    week.period = shortPeriod(first, ending);
    if (first.year() == ending.year()) week.period += ending.toString(QStringLiteral(", yyyy"));
    std::array<DecimalCents, 7> totals;
    DecimalCents sum;
    for (const Expense &expense : model_.expenses()) {
        if (expense.date < first) {
            week.hasEarlier = true;
        } else if (expense.date <= ending) {
            auto &day = totals.at(first.daysTo(expense.date));
            day = day + expense.amountCents;
            sum = sum + expense.amountCents;
        }
    }
    week.total = formatMoney(sum);
    const auto peak = *std::max_element(totals.begin(), totals.end());
    for (int i = 0; i < 7; ++i) {
        week.days[i] = {first.addDays(i).toString(QStringLiteral("ddd d")),
                        formatMoney(totals[i]), scaledBarPercent(totals[i], peak)};
    }
    return week;
}

BudgetScreen BudgetController::screen() const {
    BudgetScreen result;
    const qint64 totalBudget = model_.totalCents();
    const auto &totalSpent = model_.totalSpendingCents();
    result.totalBudget = formatMoney(DecimalCents(totalBudget));
    result.totalSpending = formatMoney(totalSpent);
    result.remaining = formatMoney(model_.remainingBudgetCents());
    result.spendingPercent = spendingPercent(totalSpent, totalBudget);

    // Per day is display-only and keeps the existing rounded-currency behaviour.
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    const QDate today = QDate::currentDate();
    result.weeklySpending = summarizeWeeklySpending(model_.expenses(), today, usEnglish);
    result.asOf = today;
    const auto budgetOrder = shownBudgetOrder();
    const auto &budgets = model_.budgets();
    QVector<int> activeRows;
    for (int row = 0; row < budgetOrder.size(); ++row) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        result.budgets.append({budget.category, formatMoney(DecimalCents(budget.amountCents)),
                               formatPeriod(budget),
                               usEnglish.toCurrencyString(budget.amountPerDay()),
                               formatMoney(standing.spent), standing.balance,
                               standing.overBudget, standing.nearLimit, standing.percent});
        if (budget.startDate <= today && today <= budget.endDate) {
            activeRows.append(row);
            if (!result.activeBudgetCategories.contains(budget.category, Qt::CaseInsensitive))
                result.activeBudgetCategories.append(budget.category);
        }
    }
    std::stable_sort(activeRows.begin(), activeRows.end(), [&](int left, int right) {
        return budgets.at(budgetOrder.at(left)).endDate < budgets.at(budgetOrder.at(right)).endDate;
    });
    qint64 totalAllowance = 0;
    for (int row : activeRows) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        const qint64 allowance = dailyAllowanceCents(standing, budget, today);
        totalAllowance += allowance;
        const QString endDate = budget.endDate.year() == today.year()
            ? budget.endDate.toString(QStringLiteral("MMM d")) : formatDate(budget.endDate);
        result.activeBudgets.append({
            row, budget.category, QStringLiteral("Ends %1").arg(endDate), standing.spending,
            standing.balance, standing.percent, standing.overBudget, perDay(allowance),
            standing.nearLimit,
        });
    }
    if (!activeRows.isEmpty()) result.dailyAllowance = formatMoney(DecimalCents(totalAllowance));

    for (qsizetype index : shownExpenseOrder())
        result.expenses.append(formatExpense(model_.expenses().at(index)));

    if (const auto &plan = model_.incomePlan()) {
        const qint64 bills = plan->billsCents();
        if (!plan->bills.isEmpty()) result.monthlyBills = formatMoney(DecimalCents(bills));
        for (const FixedBill &bill : plan->bills)
            result.bills.append({bill.name, formatMoney(DecimalCents(bill.amountCents))});
        if (plan->monthlyIncomeCents) {
            const qint64 income = *plan->monthlyIncomeCents;
            result.monthlyIncome = formatMoney(DecimalCents(income));
            // Both are non-negative qint64, so the difference cannot overflow.
            result.leftAfterBills = formatMoney(DecimalCents(income - bills));
            result.billsExceedIncome = bills > income;

            // What is left of this month's income after bills and this month's spending,
            // since both repeat every month. The budget totals above stay as they are.
            const QDate today = QDate::currentDate();
            DecimalCents monthSpent;
            for (const Expense &expense : model_.expenses()) {
                if (expense.date.year() == today.year() && expense.date.month() == today.month())
                    monthSpent = monthSpent + expense.amountCents;
            }
            result.monthSpending = formatMoney(monthSpent);
            result.leftThisMonth = formatMoney(DecimalCents(income - bills) - monthSpent);
            result.monthSpendingPercent =
                spendingPercent(monthSpent, qMax<qint64>(income - bills, 0));
        }
    }
    return result;
}

std::optional<BudgetDetails> BudgetController::budgetDetails(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    const BudgetStanding standing = standingOf(budget, model_.expenses());
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    BudgetDetails details{budget.category, formatPeriod(budget),
                          formatMoney(DecimalCents(budget.amountCents)), formatMoney(standing.spent),
                          usEnglish.toCurrencyString(budget.amountPerDay()), standing.spending,
                          standing.balance, standing.overBudget, {}};
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        if (matchesBudget(expense, budget)) details.expenses.append(formatExpense(expense));
    }
    return details;
}

std::optional<BudgetForm> BudgetController::budgetForm(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    // Budgets are whole, non-negative cents, so this is exact.
    return BudgetForm{budget.category, plainDollars(budget.amountCents), budget.startDate,
                      budget.endDate};
}

QVector<qsizetype> BudgetController::shownBudgetOrder() const {
    QVector<qsizetype> order(model_.budgets().size());
    std::iota(order.begin(), order.end(), 0);
    return order;
}

QVector<qsizetype> BudgetController::shownExpenseOrder() const {
    // Newest date first; on the same date the later entry (higher index) comes first.
    const QVector<Expense> &expenses = model_.expenses();
    QVector<qsizetype> order(expenses.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&expenses](qsizetype a, qsizetype b) {
        const QDate &dateA = expenses.at(a).date;
        const QDate &dateB = expenses.at(b).date;
        return dateA != dateB ? dateA > dateB : a > b;
    });
    return order;
}

bool BudgetController::createBudget(const QString &category, const QString &amountText,
                                    const QDate &startDate, const QDate &endDate) {
    QString error;
    qsizetype conflictIndex = -1;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    const QString message = QStringLiteral("Budget added.");
    BudgetModel next = model_;
    const bool added =
        cents && next.addBudget({category, *cents, startDate, endDate}, &error, &conflictIndex);
    if (added) {
        if (auto decision = decideBudgetChange(model_, next, next.budgets().size() - 1, message))
            return askDecision(std::move(*decision));
        model_ = std::move(next);
    }
    if (conflictIndex < 0) {
        const bool shown = commitAndShow(added, error, message);
        // The monthly plan belongs with budgets, so it is offered with the first one.
        if (shown && display_ && needsIncomeSetup() && model_.budgets().size() == 1)
            display_->askIncomeSetup();
        return shown;
    }

    // Nothing changed, so nothing is saved; the display's answer decides what happens next.
    // Only one question is open at a time, so this one replaces a pending delete or decision.
    pendingDelete_.reset();
    pendingDecision_.reset();
    pending_ = PendingBudget{conflictIndex, category, *cents, startDate, endDate};
    const Budget &existing = model_.budgets().at(conflictIndex);
    if (display_) {
        display_->askBudgetConflict(QStringLiteral("You already have a %1 budget of %2 for %3 to %4.")
                                        .arg(existing.category,
                                             formatMoney(DecimalCents(existing.amountCents)),
                                             formatDate(existing.startDate),
                                             formatDate(existing.endDate)));
    }
    return false;
}

bool BudgetController::resolveBudgetConflict(ConflictChoice choice) {
    const std::optional<PendingBudget> pending = std::exchange(pending_, std::nullopt);
    if (!pending) return false;
    switch (choice) {
    case ConflictChoice::UpdateExisting: {
        QString error;
        BudgetModel next = model_;
        if (!next.replaceBudget(
                pending->conflictIndex,
                {pending->category, pending->amountCents, pending->startDate, pending->endDate},
                &error))
            return commitAndShow(false, error, {});
        const QString message = QStringLiteral("Budget updated.");
        if (auto decision = decideBudgetChange(model_, next, pending->conflictIndex, message))
            return askDecision(std::move(*decision));
        model_ = std::move(next);
        return commitAndShow(true, {}, message);
    }
    case ConflictChoice::ChooseAnotherCategory:
        if (display_)
            display_->showMessage(QStringLiteral("Choose another category for this budget."), false);
        return true;
    case ConflictChoice::Cancel:
        if (display_) display_->showMessage(QStringLiteral("Budget not added."), false);
        return true;
    }
    return false;
}

bool BudgetController::updateBudgetAmount(int row, const QString &amountText) {
    QString error;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    BudgetModel next = model_;
    if (!cents || !next.updateBudgetAmount(row, *cents, &error))
        return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Budget amount updated.");
    if (auto decision = decideBudgetChange(model_, next, row, message))
        return askDecision(std::move(*decision));
    model_ = std::move(next);
    return commitAndShow(true, {}, message);
}

bool BudgetController::updateBudget(int shownRow, const QString &category,
                                    const QString &amountText, const QDate &startDate,
                                    const QDate &endDate) {
    QString error;
    const std::optional<qint64> cents = BudgetModel::parseBudgetAmount(amountText, &error);
    const auto order = shownBudgetOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    BudgetModel next = model_;
    if (!cents || !next.replaceBudget(index, {category, *cents, startDate, endDate}, &error))
        return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Budget updated.");
    if (auto decision = decideBudgetChange(model_, next, index, message))
        return askDecision(std::move(*decision));
    model_ = std::move(next);
    return commitAndShow(true, {}, message);
}

bool BudgetController::addExpense(const QString &amountText, const QDate &date,
                                  const QString &category, const QStringList &tags,
                                  const QString &name) {
    QString error;
    BudgetModel next = model_;
    if (!next.addExpense(amountText, date, category, tags, name, QString(), &error))
        return commitAndShow(false, error, {});
    const qsizetype index = next.expenses().size() - 1;
    return saveExpenseChange(std::move(next), index, QStringLiteral("Expense saved."));
}

std::optional<ExpenseForm> BudgetController::expenseForm(int shownRow) const {
    const auto order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(order.at(shownRow));
    return ExpenseForm{expense.amountCents.toDollarsString(), expense.date, expense.category,
                       expense.tags, expense.name, expense.note};
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category) {
    const auto form = expenseForm(shownRow);
    return updateExpense(shownRow, amountText, date, category, form ? form->tags : QStringList{});
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags) {
    const auto order = shownExpenseOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    QString error;
    BudgetModel next = model_;
    if (!next.replaceExpense(index, amountText, date, category, tags, &error))
        return commitAndShow(false, error, {});
    return saveExpenseChange(std::move(next), index, QStringLiteral("Expense updated."));
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags,
                                     const QString &name) {
    const auto order = shownExpenseOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    const QString note = index >= 0 ? model_.expenses().at(index).note : QString();
    QString error;
    BudgetModel next = model_;
    if (!next.replaceExpense(index, amountText, date, category, tags, name, note, &error))
        return commitAndShow(false, error, {});
    return saveExpenseChange(std::move(next), index, QStringLiteral("Expense updated."));
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags,
                                     const QString &name, const QString &note) {
    const auto order = shownExpenseOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    QString error;
    BudgetModel next = model_;
    if (!next.replaceExpense(index, amountText, date, category, tags, name, note, &error))
        return commitAndShow(false, error, {});
    return saveExpenseChange(std::move(next), index, QStringLiteral("Expense updated."));
}

bool BudgetController::saveExpenseChange(BudgetModel next, qsizetype index,
                                         const QString &message) {
    if (auto decision = decideExpenseChange(model_, next, index, message, askedOverBudgets_))
        return askDecision(std::move(*decision));
    model_ = std::move(next);
    return showSavedExpense(index, message);
}

bool BudgetController::showSavedExpense(qsizetype index, QString message) {
    const Expense &expense = model_.expenses().at(index);
    bool overBudget = false;
    for (const Budget &budget : model_.budgets()) {
        if (!matchesBudget(expense, budget)) continue;
        const BudgetStanding standing = standingOf(budget, model_.expenses());
        overBudget = standing.overBudget;
        if (overBudget)
            message += QStringLiteral(" %1 is %2 budget.").arg(budget.category, standing.balance);
        else if (standing.nearLimit)
            message += QStringLiteral(" %1 has used %2% of its budget: %3.")
                           .arg(budget.category).arg(standing.percent).arg(standing.balance);
        break;
    }
    return commitAndShow(true, {}, message, overBudget);
}

bool BudgetController::needsIncomeSetup() const {
    return !model_.incomePlan();
}

IncomeForm BudgetController::incomeForm() const {
    IncomeForm form;
    const auto &plan = model_.incomePlan();
    if (!plan) return form;
    if (plan->monthlyIncomeCents) form.monthlyIncome = plainDollars(*plan->monthlyIncomeCents);
    for (const FixedBill &bill : plan->bills)
        form.bills.append({bill.name, plainDollars(bill.amountCents)});
    return form;
}

bool BudgetController::saveIncomePlan(const QString &incomeText,
                                      const QVector<BillEntry> &bills) {
    QString error;
    IncomePlan plan;
    bool parsed = true;
    if (!incomeText.trimmed().isEmpty()) {
        const auto income =
            BudgetModel::parseWholeCents(incomeText, QStringLiteral("Monthly income"), &error);
        parsed = income.has_value();
        if (income) plan.monthlyIncomeCents = *income;
    }
    for (qsizetype i = 0; parsed && i < bills.size(); ++i) {
        const BillEntry &entry = bills.at(i);
        if (entry.amount.trimmed().isEmpty()) continue;
        const QString name = entry.name.trimmed();
        if (name.isEmpty()) {
            error = QStringLiteral("Give each bill that has an amount a name.");
            parsed = false;
            break;
        }
        const auto cents = BudgetModel::parseWholeCents(entry.amount, name, &error);
        parsed = cents.has_value();
        if (cents) plan.bills.append({name, *cents});
    }
    BudgetModel next = model_;
    if (!parsed || !next.setIncomePlan(plan, &error)) return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Income and bills saved.");
    if (auto decision = decidePlanChange(model_, next, message))
        return askDecision(std::move(*decision));
    model_ = std::move(next);
    return commitAndShow(true, {}, message);
}

bool BudgetController::skipIncomeSetup() {
    QString error;
    const bool saved = model_.setIncomePlan(IncomePlan{}, &error);
    return commitAndShow(saved, error,
                         QStringLiteral("Skipped. You can add income and bills from Budgets anytime."));
}

bool BudgetController::requestDeleteBudget(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose a budget to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const Budget &budget = model_.budgets().at(index);
    return askDelete(*deleteCandidate(PendingDelete::Kind::Budget, index),
                     QStringLiteral("Delete the %1 budget of %2 for %3 to %4?")
                         .arg(budget.category, formatMoney(DecimalCents(budget.amountCents)),
                              formatDate(budget.startDate), formatDate(budget.endDate)));
}

bool BudgetController::requestDeleteExpense(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose an expense to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const Expense &expense = model_.expenses().at(index);
    return askDelete(*deleteCandidate(PendingDelete::Kind::Expense, index),
                     QStringLiteral("Delete the %1 expense of %2 on %3?")
                         .arg(expense.category.isEmpty() ? QStringLiteral("uncategorized")
                                                         : expense.category,
                              formatMoney(expense.amountCents), formatDate(expense.date)));
}

bool BudgetController::resolveDelete(DeleteChoice choice) {
    const std::optional<PendingDelete> pending = std::exchange(pendingDelete_, std::nullopt);
    // A copy that no longer matches means the item moved, so deleting by index could
    // remove something the user never confirmed.
    const auto stillAtIndex = [this](const PendingDelete &named) {
        const auto fields = [](const PendingDelete &item) {
            return std::tie(item.category, item.amountCents, item.tags, item.startDate, item.endDate);
        };
        const std::optional<PendingDelete> current = deleteCandidate(named.kind, named.index);
        return current && fields(*current) == fields(named);
    };
    const bool cancelled = pending && choice == DeleteChoice::Cancel;
    if (!pending || cancelled || !stillAtIndex(*pending)) {
        if (display_) display_->showMessage(QStringLiteral("Nothing was deleted."), false);
        return cancelled;
    }

    QString error;
    if (pending->kind == PendingDelete::Kind::Budget) {
        const bool removed = model_.removeBudget(pending->index, &error);
        return commitAndShow(removed, error, QStringLiteral("Budget deleted."));
    }
    const bool removed = model_.removeExpense(pending->index, &error);
    return commitAndShow(removed, error, QStringLiteral("Expense deleted."));
}

std::optional<BudgetController::PendingDelete>
BudgetController::deleteCandidate(PendingDelete::Kind kind, qsizetype index) const {
    if (kind == PendingDelete::Kind::Budget) {
        if (index < 0 || index >= model_.budgets().size()) return std::nullopt;
        const Budget &budget = model_.budgets().at(index);
        return PendingDelete{kind, index, budget.category,
                             DecimalCents(budget.amountCents).toString(), {}, budget.startDate,
                             budget.endDate};
    }
    if (index < 0 || index >= model_.expenses().size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(index);
    return PendingDelete{kind, index, expense.category, expense.amountCents.toString(),
                         expense.tags, expense.date, QDate()};
}

// Nothing changes until the display's answer comes back through resolveDelete.
bool BudgetController::askDelete(const PendingDelete &candidate, const QString &question) {
    // Only one question is open at a time, so this one replaces a pending duplicate question
    // or decision.
    pending_.reset();
    pendingDecision_.reset();
    pendingDelete_ = candidate;
    if (display_) display_->askDeleteConfirmation(question);
    return true;
}

bool BudgetController::askDecision(BudgetDecision decision) {
    // Only one question is open at a time, so this one replaces any other.
    pending_.reset();
    pendingDelete_.reset();
    pendingDecision_ = std::make_unique<BudgetDecision>(std::move(decision));
    if (display_) display_->askDecision(pendingDecision_->prompt);
    return false;
}

bool BudgetController::resolveDecision(DecisionChoice choice) {
    const std::unique_ptr<BudgetDecision> decision = std::move(pendingDecision_);
    if (!decision || choice == DecisionChoice::Dismiss) return false;
    // Saving the copy made when asking would undo whatever changed since.
    if (!stillCurrent(*decision, model_)) {
        if (display_) display_->showMessage(QStringLiteral("Nothing was changed."), false);
        return false;
    }
    std::optional<BudgetModel> &chosen =
        choice == DecisionChoice::Left ? decision->left : decision->right;
    if (!chosen) {
        if (display_ && !decision->leftMessage.isEmpty())
            display_->showMessage(decision->leftMessage, false);
        return false;
    }
    model_ = std::move(*chosen);
    // Answered once, so this budget going over again keeps the usual warning instead.
    if (!decision->overBudget.isEmpty()) askedOverBudgets_.insert(decision->overBudget);
    if (decision->expenseIndex >= 0)
        return showSavedExpense(decision->expenseIndex, decision->savedMessage);
    return commitAndShow(true, {}, decision->savedMessage);
}

// On success, saves the change, then shows the new screen and a confirmation, or the save
// error. A failed save does not undo the change, so the action still succeeds. On failure,
// nothing is saved and only the error is shown.
bool BudgetController::commitAndShow(bool succeeded, const QString &error,
                                     const QString &successMessage, bool successIsWarning) {
    // Every action ends here, and any action ends a pending question.
    pending_.reset();
    pendingDelete_.reset();
    pendingDecision_.reset();
    if (!succeeded) {
        if (display_) display_->showMessage(error, true);
        return false;
    }
    QString saveError;
    const bool saved = !store_ || store_->save(model_, &saveError);
    if (display_) {
        display_->showScreen(screen());
        if (saved)
            display_->showMessage(successMessage, successIsWarning);
        else
            display_->showMessage(QStringLiteral("Your change was not saved: ") + saveError, true);
    }
    return true;
}

QDate BudgetController::shiftSpendingPeriod(SpendingPeriod period, const QDate &anchor,
                                            int moves) const {
    return shiftPeriod(period, anchor, moves);
}

namespace {
struct PeriodTitles {
    QString title;       // "December 2026", "Week of Nov 29", "Q4 2026", "2026"
    QString shortTitle;  // "December", "Week of Nov 29", "Q4", "2026"
};

PeriodTitles periodTitles(SpendingPeriod period, const QDate &start, const QDate &end) {
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    PeriodTitles titles;
    switch (period) {
    case SpendingPeriod::Week:
        titles.title = shortPeriod(start, end);
        titles.shortTitle = titles.title;
        break;
    case SpendingPeriod::Month:
        titles.title = usEnglish.toString(start, QStringLiteral("MMMM yyyy"));
        titles.shortTitle = usEnglish.toString(start, QStringLiteral("MMMM"));
        break;
    case SpendingPeriod::Quarter:
        titles.shortTitle = QStringLiteral("Q%1").arg((start.month() - 1) / 3 + 1);
        titles.title = QStringLiteral("%1 %2").arg(titles.shortTitle).arg(start.year());
        break;
    case SpendingPeriod::Year:
        titles.title = QString::number(start.year());
        titles.shortTitle = titles.title;
        break;
    }
    return titles;
}

QString periodUnit(SpendingPeriod period, int count) {
    QString unit;
    switch (period) {
    case SpendingPeriod::Week: unit = QStringLiteral("week"); break;
    case SpendingPeriod::Month: unit = QStringLiteral("month"); break;
    case SpendingPeriod::Quarter: unit = QStringLiteral("quarter"); break;
    case SpendingPeriod::Year: unit = QStringLiteral("year"); break;
    }
    return count == 1 ? unit : unit + QLatin1Char('s');
}

double dollarsAsDouble(const DecimalCents &cents) { return cents.toDollarsString().toDouble(); }

// Slices for the rows, with their shares of the rows' total and bars against the largest.
QVector<SpendingSlice> sliceRows(const QVector<CategorySpend> &rows) {
    QVector<DecimalCents> amounts;
    double largest = 0;
    for (const CategorySpend &entry : rows) {
        amounts.append(entry.spend);
        largest = qMax(largest, dollarsAsDouble(entry.spend));
    }
    const QVector<int> percents = roundedPercents(amounts);
    QVector<SpendingSlice> slices;
    for (int i = 0; i < rows.size(); ++i) {
        const CategorySpend &entry = rows.at(i);
        const double value = dollarsAsDouble(entry.spend);
        slices.append({entry.category, formatMoney(entry.spend),
                       QStringLiteral("%1%").arg(percents.at(i)), value, entry.isBills, QString(),
                       largest > 0 ? value / largest : 0.0});
    }
    return slices;
}

// "+$42.00 more", "$18.00 less" or "Same".
QString changeText(const DecimalCents &difference) {
    if (difference == 0) return QStringLiteral("Same");
    if (difference.isNegative()) return formatMoney(DecimalCents() - difference) + QStringLiteral(" less");
    return QLatin1Char('+') + formatMoney(difference) + QStringLiteral(" more");
}

// "+$42.00 more than average", "$18.00 less than November 2026" or "Same as average".
QString totalChangeText(const DecimalCents &difference, const QString &against) {
    if (difference == 0) return QStringLiteral("Same as ") + against;
    return changeText(difference) + QStringLiteral(" than ") + against;
}

// Replaces the breakdown for an Average or vs. view. start is the period's first day, split
// its spending by category, and currentTotal that split added up.
void applyComparison(SpendingScreen &screen, const BudgetModel &model, const QDate &start,
                     bool includeBills, const QVector<CategorySpend> &split,
                     const DecimalCents &currentTotal) {
    QVector<CategorySpend> other;
    DecimalCents otherTotal;
    QString against;
    if (screen.compare == SpendingCompare::VsLastPeriod) {
        const QDate previousStart = shiftPeriod(screen.period, screen.anchor, -1);
        const QDate previousEnd = start.addDays(-1);
        against = periodTitles(screen.period, previousStart, previousEnd).title;
        other = spendByCategory(model, previousStart, previousEnd, includeBills);
        screen.compareNote = QStringLiteral("Compared with ") + against;
        for (const CategorySpend &entry : other) otherTotal = otherTotal + entry.spend;
    } else {
        const SpendingAverage average = averageSpending(model, screen.period, screen.anchor, includeBills);
        if (average.periods == 0) {
            screen.notEnoughHistory = true;
            screen.compareNote = QStringLiteral("Not enough history yet");
            screen.slices.clear();
            return;
        }
        screen.compareNote = QStringLiteral("Average of the last %1 %2 with spending")
                                 .arg(average.periods)
                                 .arg(periodUnit(screen.period, average.periods));
        if (screen.compare == SpendingCompare::Average) {
            screen.slices = sliceRows(average.categories);
            screen.compareTotal = formatMoney(average.total);
            screen.breakdownLabel = QStringLiteral("Average per %1").arg(periodUnit(screen.period, 1));
            screen.breakdownTotal = screen.compareTotal;
            return;
        }
        against = QStringLiteral("average");
        other = average.categories;
        otherTotal = average.total;  // the mean of period totals, not the rounded rows added up
    }

    screen.compareTotal = totalChangeText(currentTotal - otherTotal, against);

    const QVector<CategoryChange> changes = compareSpending(split, other);
    QVector<CategorySpend> rows;
    QVector<double> sizes;
    double largest = 0;
    for (const CategoryChange &change : changes) {
        rows.append({change.category, change.current, change.isBills});
        sizes.append(qAbs(dollarsAsDouble(change.difference())));
        largest = qMax(largest, sizes.last());
    }
    screen.slices = sliceRows(rows);
    for (int i = 0; i < changes.size(); ++i) {
        const CategoryChange &change = changes.at(i);
        SpendingSlice &slice = screen.slices[i];
        slice.change = change.isNew() ? QStringLiteral("New") : changeText(change.difference());
        slice.fraction = largest > 0 ? sizes.at(i) / largest : 0.0;
    }
}
}  // namespace

SpendingScreen BudgetController::spendingScreen(SpendingPeriod period, const QDate &anchor,
                                                int selected, bool includeBills,
                                                SpendingCompare compare) const {
    const QLocale usEnglish(QLocale::English, QLocale::UnitedStates);
    const SpendingReport report = buildSpendingReport(model_, period, anchor);
    const auto &plan = model_.incomePlan();

    SpendingScreen screen;
    screen.period = period;
    screen.anchor = anchor;
    screen.hasIncome = plan && plan->monthlyIncomeCents.has_value();
    screen.hasBills = plan && plan->billsCents() > 0;
    screen.includeBills = includeBills;
    const PeriodTitles titles = periodTitles(period, report.start, report.end);
    screen.title = titles.title;
    QString shortTitle = titles.shortTitle;

    // Bar heights only; every amount shown stays exact.
    double peak = 0;
    for (const SpendingStep &step : report.steps) {
        peak = qMax(peak, step.spend.toDollarsString().toDouble());
        if (step.incomeCents) peak = qMax(peak, *step.incomeCents / 100.0);
    }
    const ChartScale scale = chartScale(peak, usEnglish);
    screen.topTick = scale.topTick;
    screen.middleTick = scale.middleTick;
    for (const SpendingStep &step : report.steps) {
        SpendingBar bar;
        switch (period) {
        case SpendingPeriod::Week:
            bar.label = usEnglish.toString(step.start, QStringLiteral("ddd"));
            bar.period = formatDate(step.start);
            break;
        case SpendingPeriod::Month:
            // The day the week starts; the month is in the title. "Dec 20" doesn't fit five
            // bars on a phone.
            bar.label = QString::number(step.start.day());
            bar.period = shortPeriod(step.start, step.end);
            break;
        case SpendingPeriod::Quarter:
        case SpendingPeriod::Year:
            bar.label = usEnglish.toString(step.start, QStringLiteral("MMM"));
            bar.period = usEnglish.toString(step.start, QStringLiteral("MMMM yyyy"));
            break;
        }
        bar.spend = formatMoney(step.spend);
        bar.spendFraction = qMin(1.0, step.spend.toDollarsString().toDouble() / scale.top);
        if (step.incomeCents) {
            bar.income = formatMoney(DecimalCents(*step.incomeCents));
            bar.incomeFraction = qMin(1.0, *step.incomeCents / 100.0 / scale.top);
        }
        screen.bars.append(bar);
    }

    screen.selected = selected >= 0 && selected < report.steps.size() ? selected : -1;
    QDate from = report.start;
    QDate to = report.end;
    DecimalCents spend;
    qint64 income = 0;
    if (screen.selected >= 0) {
        const SpendingStep &step = report.steps.at(screen.selected);
        from = step.start;
        to = step.end;
        spend = step.spend;
        income = step.incomeCents.value_or(0);
        screen.selectionTitle = screen.bars.at(screen.selected).period;
        shortTitle = screen.selectionTitle;
    } else {
        for (const SpendingStep &step : report.steps) {
            spend = spend + step.spend;
            income += step.incomeCents.value_or(0);
        }
        screen.selectionTitle = screen.title;
    }
    screen.spend = formatMoney(spend);
    screen.hasSpending = spend != 0;
    const qint64 bills = screen.hasBills && includeBills ? spreadMonthly(plan->billsCents(), from, to) : 0;
    if (screen.hasIncome) {
        screen.income = formatMoney(DecimalCents(income));
        const DecimalCents net = DecimalCents(income) - spend - DecimalCents(bills);
        screen.net = formatMoney(net);
        screen.netNegative = net.isNegative();
    }

    const QVector<CategorySpend> split = spendByCategory(model_, from, to, includeBills);
    DecimalCents breakdown;
    for (const CategorySpend &entry : split) breakdown = breakdown + entry.spend;
    screen.slices = sliceRows(split);
    screen.breakdownLabel = QStringLiteral("Total in %1").arg(shortTitle);
    screen.breakdownTotal = formatMoney(breakdown);

    screen.compareAvailable = screen.selected < 0;
    if (screen.compareAvailable && compare != SpendingCompare::ThisPeriod) {
        screen.compare = compare;
        applyComparison(screen, model_, from, includeBills, split, breakdown);
    }
    return screen;
}


namespace {
TransactionRow transactionRow(const Expense &expense, int shownRow) {
    const QString category =
        expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category;
    return {shownRow,
            expense.name.isEmpty() ? category : expense.name,
            expense.name,
            category,
            formatDate(expense.date),
            formatMoney(expense.amountCents),
            expense.tags,
            expense.note,
            expense.date};
}

bool containsIgnoringCase(const QStringList &list, const QString &text) {
    return list.contains(text, Qt::CaseInsensitive);
}

// Why the filter's amount range cannot be applied, or empty when it can.
QString amountRangeError(const std::optional<QString> &min, const std::optional<QString> &max,
                         const TransactionFilter &filter) {
    if (!filter.minAmount.trimmed().isEmpty() && !min)
        return QStringLiteral("Enter a valid minimum amount.");
    if (!filter.maxAmount.trimmed().isEmpty() && !max)
        return QStringLiteral("Enter a valid maximum amount.");
    if (min && max && ExpenseAmountFilter::compare(*min, *max) > 0)
        return QStringLiteral("Minimum must not exceed maximum.");
    return {};
}

QString movedMessage(int count, const QString &category) {
    return QStringLiteral("Rule saved. %1 %2 moved to %3.")
        .arg(count)
        .arg(count == 1 ? QStringLiteral("transaction") : QStringLiteral("transactions"),
             category);
}
}

TransactionsScreen BudgetController::transactionsScreen(const TransactionFilter &filter) const {
    const QVector<Expense> &expenses = model_.expenses();
    TransactionsScreen screen;
    screen.totalCount = static_cast<int>(expenses.size());
    screen.categories = ruleCategories();
    bool anyUncategorized = false;
    for (const Expense &expense : expenses) {
        if (expense.category.isEmpty()) anyUncategorized = true;
        else if (!containsIgnoringCase(screen.categories, expense.category))
            screen.categories.append(expense.category);
        for (const QString &tag : expense.tags)
            if (!containsIgnoringCase(screen.tags, tag)) screen.tags.append(tag);
    }
    if (anyUncategorized) screen.categories.append(QStringLiteral("Uncategorized"));
    std::sort(screen.tags.begin(), screen.tags.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });

    const auto min = ExpenseAmountFilter::normalize(filter.minAmount);
    const auto max = ExpenseAmountFilter::normalize(filter.maxAmount);
    screen.error = amountRangeError(min, max, filter);

    const bool anyDate = filter.from.isValid() || filter.to.isValid();
    const bool anyAmount = min || max || !filter.minAmount.trimmed().isEmpty() ||
                           !filter.maxAmount.trimmed().isEmpty();
    screen.activeFilters = (filter.categories.isEmpty() ? 0 : 1) + (filter.tags.isEmpty() ? 0 : 1) +
                           (anyDate ? 1 : 0) + (anyAmount ? 1 : 0);
    if (!screen.error.isEmpty()) return screen;

    const QString query = filter.query.trimmed();
    const QVector<qsizetype> order = shownExpenseOrder();
    QDate monthStart;
    DecimalCents monthTotal;
    const auto closeMonth = [&] {
        if (!screen.months.isEmpty()) screen.months.last().total = formatMoney(monthTotal);
    };
    for (int row = 0; row < order.size(); ++row) {
        const Expense &expense = expenses.at(order.at(row));
        if (!query.isEmpty() && !expense.name.contains(query, Qt::CaseInsensitive)) continue;
        const QString category =
            expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category;
        if (!filter.categories.isEmpty() && !containsIgnoringCase(filter.categories, category))
            continue;
        if (!filter.tags.isEmpty()) {
            bool tagged = false;
            for (const QString &tag : expense.tags)
                tagged = tagged || containsIgnoringCase(filter.tags, tag);
            if (!tagged) continue;
        }
        if (filter.from.isValid() && expense.date < filter.from) continue;
        if (filter.to.isValid() && expense.date > filter.to) continue;
        const QString dollars = *ExpenseAmountFilter::normalize(expense.amountCents.toDollarsString());
        if (min && ExpenseAmountFilter::compare(dollars, *min) < 0) continue;
        if (max && ExpenseAmountFilter::compare(dollars, *max) > 0) continue;

        if (screen.months.isEmpty() || monthStart.year() != expense.date.year() ||
            monthStart.month() != expense.date.month()) {
            closeMonth();
            monthStart = expense.date;
            monthTotal = DecimalCents();
            screen.months.append({QLocale(QLocale::English, QLocale::UnitedStates)
                                      .toString(expense.date, QStringLiteral("MMMM yyyy")),
                                  QString(), {}});
        }
        monthTotal = monthTotal + expense.amountCents;
        screen.months.last().rows.append(transactionRow(expense, row));
        ++screen.matchCount;
    }
    closeMonth();
    return screen;
}

QString BudgetController::suggestCategory(const QString &name) const {
    return suggestedCategory(name, model_.rules(), model_.disabledBuiltInRules()).value_or(QString());
}

RulesScreen BudgetController::rulesScreen() const {
    RulesScreen screen;
    screen.categories = ruleCategories();
    for (const CategoryRule &rule : model_.rules())
        screen.userRules.append({rule.matchText, rule.category, false, true});
    for (const CategoryRule &rule : builtInCategoryRules())
        screen.builtInRules.append(
            {rule.matchText, rule.category, true,
             !containsIgnoringCase(model_.disabledBuiltInRules(), rule.matchText)});
    return screen;
}

RulePreview BudgetController::previewRule(const QString &matchText, const QString &category) const {
    RulePreview preview;
    const QString text = matchText.simplified();
    if (text.size() < minRuleMatchLength) {
        preview.error = QStringLiteral("A rule needs at least %1 characters to match.")
                            .arg(minRuleMatchLength);
        return preview;
    }
    if (text.size() > maxRuleMatchLength) {
        preview.error = QStringLiteral("A rule can match at most %1 characters.")
                            .arg(maxRuleMatchLength);
        return preview;
    }
    if (!ruleCategories().contains(category.trimmed(), Qt::CaseInsensitive)) {
        preview.error = QStringLiteral("Choose a category for the rule.");
        return preview;
    }
    for (const CategoryRule &rule : model_.rules()) {
        if (normalizedRuleText(rule.matchText) == normalizedRuleText(text)) {
            preview.error = QStringLiteral("A rule for %1 already exists.").arg(rule.matchText);
            return preview;
        }
    }
    const QVector<qsizetype> order = shownExpenseOrder();
    for (int row = 0; row < order.size(); ++row) {
        const Expense &expense = model_.expenses().at(order.at(row));
        if (!ruleMatches(expense.name, text)) continue;
        preview.matches.append(transactionRow(expense, row));
        if (expense.category.compare(category.trimmed(), Qt::CaseInsensitive) != 0)
            ++preview.changeCount;
    }
    preview.matchCount = static_cast<int>(preview.matches.size());
    return preview;
}

bool BudgetController::addRule(const QString &matchText, const QString &category,
                               bool changeExisting) {
    QString error;
    if (!model_.addRule({matchText, category}, &error)) return commitAndShow(false, error, {});
    const CategoryRule rule = model_.rules().last();
    int moved = 0;
    for (qsizetype i = 0; changeExisting && i < model_.expenses().size(); ++i) {
        const Expense expense = model_.expenses().at(i);
        if (!ruleMatches(expense.name, rule.matchText) ||
            expense.category.compare(rule.category, Qt::CaseInsensitive) == 0)
            continue;
        if (!model_.replaceExpense(i, expense.amountCents.toDollarsString(), expense.date,
                                   rule.category, expense.tags, expense.name, expense.note,
                                   &error))
            return commitAndShow(false, error, {});
        ++moved;
    }
    return commitAndShow(true, {},
                         moved == 0 ? QStringLiteral("Rule saved.")
                                    : movedMessage(moved, rule.category));
}

bool BudgetController::updateRule(int row, const QString &matchText, const QString &category) {
    QString error;
    const bool updated = model_.updateRule(row, {matchText, category}, &error);
    return commitAndShow(updated, error, QStringLiteral("Rule updated."));
}

bool BudgetController::moveRule(int from, int to) {
    QString error;
    const bool moved = model_.moveRule(from, to, &error);
    return commitAndShow(moved, error, QStringLiteral("Rule moved."));
}

bool BudgetController::removeRule(int row) {
    QString error;
    const bool removed = model_.removeRule(row, &error);
    return commitAndShow(removed, error, QStringLiteral("Rule deleted."));
}

bool BudgetController::setBuiltInRuleEnabled(const QString &matchText, bool enabled) {
    QString error;
    const bool changed = model_.setBuiltInRuleEnabled(matchText, enabled, &error);
    return commitAndShow(changed, error,
                         enabled ? QStringLiteral("Rule turned on.")
                                 : QStringLiteral("Rule turned off."));
}

bool BudgetController::offersRuleFor(int shownRow) const {
    const auto order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size()) return false;
    // A name too short to be a rule's match text could not be saved by "Always".
    const QString name = model_.expenses().at(order.at(shownRow)).name.simplified();
    return name.size() >= minRuleMatchLength && !categoryFor(name, model_.rules()).has_value();
}

#include "BudgetSummary.h"

namespace {
// The share of `limit` that `spent` is, 0 to 1; 0 for a limit of nothing, so a bar never divides by zero.
double spentShare(const DecimalCents &spent, qint64 limit) {
    if (limit <= 0) return 0;
    return std::min(1.0, spent.toString().toDouble() / limit);
}

// "Covers Nov 15 – Jan 14"; both years only when they differ.
QString coversText(const Budget &budget) {
    const bool sameYear = budget.startDate.year() == budget.endDate.year();
    const QString format = sameYear ? QStringLiteral("MMM d") : QStringLiteral("MMM d, yyyy");
    return QStringLiteral("Covers %1 – %2")
        .arg(budget.startDate.toString(format), budget.endDate.toString(format));
}

QString monthPaceLine(const BudgetMonthSummary &summary, const QDate &today, bool overBudget) {
    if (summary.timing == MonthTiming::Past) return QStringLiteral("Final");
    if (summary.timing == MonthTiming::Future)
        return QStringLiteral("Starts %1").arg(summary.firstDay.toString(QStringLiteral("MMM d")));
    if (overBudget) return QStringLiteral("You're over for this month.");
    if (summary.monthlyBudgetCents == 0) return QStringLiteral("Set a monthly budget");

    // The month as one budget, so the per-day figure follows the same rounding as a budget's.
    const Budget month{QString(), summary.monthlyBudgetCents, summary.firstDay, summary.lastDay};
    const BudgetStanding standing{summary.spentCents, QString(), QString(), false, 0, false};
    const qint64 daysLeft = today.daysTo(summary.lastDay) + 1;
    return QStringLiteral("That's %1 for %2.")
        .arg(perDay(dailyAllowanceCents(standing, month, today)),
             daysLeft == 1 ? QStringLiteral("today")
                           : QStringLiteral("the next %1 days").arg(daysLeft));
}

BudgetMonthRow monthRow(const Budget &budget, const BudgetMonthCategory &category,
                        const QDate &today) {
    const DecimalCents limit(budget.amountCents);
    const bool over = category.actualCents > limit;
    BudgetMonthRow row;
    row.shownRow = static_cast<int>(category.budgetIndex);
    row.category = budget.category;
    row.budgeted = formatMoney(limit);
    row.actual = formatMoney(category.actualCents);
    row.remaining = over ? QStringLiteral("%1 over").arg(formatMoney(category.actualCents - limit))
                         : QStringLiteral("%1 left").arg(formatMoney(limit - category.actualCents));
    if (!category.wholeMonth) row.covers = coversText(budget);
    row.spentFraction = spentShare(category.actualCents, budget.amountCents);
    if (budget.startDate <= today && today <= budget.endDate) row.paceFraction = category.paceFraction;
    row.status = category.status;
    return row;
}

// Whole cents of every bill that has an amount, or nothing when one does not parse or they
// add up to more than qint64 holds. Summed as DecimalCents so the check itself cannot wrap.
std::optional<DecimalCents> billsTotalCents(const QVector<BillEntry> &bills) {
    DecimalCents total;
    for (const BillEntry &bill : bills) {
        if (bill.amount.trimmed().isEmpty()) continue;
        const auto cents = BudgetModel::parseWholeCents(bill.amount, bill.name, nullptr);
        if (!cents) return std::nullopt;
        total = total + DecimalCents(*cents);
        if (total > DecimalCents(std::numeric_limits<qint64>::max())) return std::nullopt;
    }
    return total;
}

// Everything the Set up your month sheet sent, checked on its own before any of it is saved.
struct ParsedMonthPlan {
    IncomePlan plan;
    std::optional<qint64> monthlyBudgetCents;
};

std::optional<ParsedMonthPlan> parseMonthPlan(const MonthPlanEntry &entry, QString *error) {
    ParsedMonthPlan parsed;
    if (entry.source == MoneySource::Income) {
        const auto income =
            BudgetModel::parseWholeCents(entry.incomeText, QStringLiteral("Monthly income"), error);
        if (!income) return std::nullopt;
        parsed.plan.monthlyIncomeCents = *income;
    }
    for (const BillEntry &bill : entry.bills) {
        if (bill.amount.trimmed().isEmpty()) continue;
        const QString name = bill.name.trimmed();
        if (name.isEmpty()) {
            *error = QStringLiteral("Give each bill that has an amount a name.");
            return std::nullopt;
        }
        const auto cents = BudgetModel::parseWholeCents(bill.amount, name, error);
        if (!cents) return std::nullopt;
        parsed.plan.bills.append({name, *cents});
    }
    if (!entry.monthlyBudgetText.trimmed().isEmpty()) {
        parsed.monthlyBudgetCents = BudgetModel::parseWholeCents(
            entry.monthlyBudgetText, QStringLiteral("Monthly budget"), error);
        if (!parsed.monthlyBudgetCents) return std::nullopt;
    }
    return parsed;
}
}  // namespace

BudgetMonthScreen BudgetController::budgetMonthScreen(int year, int month) const {
    return budgetMonthScreen(year, month, QDate::currentDate());
}

BudgetMonthScreen BudgetController::budgetMonthScreen(int year, int month,
                                                      const QDate &today) const {
    const BudgetMonthSummary summary = buildBudgetMonth(model_, year, month, today);
    BudgetMonthScreen screen;
    screen.year = year;
    screen.month = month;
    screen.title = summary.firstDay.toString(QStringLiteral("MMMM yyyy")) + QStringLiteral(" Budget");
    screen.isCurrent = summary.timing == MonthTiming::Current;
    screen.isPast = summary.timing == MonthTiming::Past;
    screen.isFuture = summary.timing == MonthTiming::Future;

    screen.hasMonthlyBudget = summary.hasMonthlyBudget;
    screen.monthlyBudget = formatMoney(DecimalCents(summary.monthlyBudgetCents));
    screen.spent = formatMoney(summary.spentCents);
    screen.remaining = formatMoney(summary.remainingCents);
    screen.overBudget = summary.remainingCents.isNegative();
    screen.leftToSpend = formatMoney(screen.overBudget ? DecimalCents() - summary.remainingCents
                                                       : summary.remainingCents);
    screen.leftToSpendLabel =
        screen.overBudget ? QStringLiteral("Over budget") : QStringLiteral("Left to spend");
    screen.leftOf = QStringLiteral("of %1").arg(screen.monthlyBudget);
    screen.paceLine = monthPaceLine(summary, today, screen.overBudget);
    screen.spentFraction = spentShare(summary.spentCents, summary.monthlyBudgetCents);
    screen.status = summary.status;

    const std::optional<IncomePlan> &plan = model_.incomePlan();
    const bool hasIncome = plan && plan->monthlyIncomeCents;
    screen.hasPlan = hasIncome || (plan && !plan->bills.isEmpty()) || summary.hasMonthlyBudget;
    screen.source = hasIncome ? MoneySource::Income : MoneySource::Allowance;
    if (hasIncome) screen.income = formatMoney(DecimalCents(*plan->monthlyIncomeCents));
    if (plan && !plan->bills.isEmpty())
        screen.fixedBills = formatMoney(DecimalCents(plan->billsCents()));
    if (hasIncome && summary.hasMonthlyBudget) {
        const DecimalCents savings = DecimalCents(*plan->monthlyIncomeCents) -
                                     DecimalCents(plan->billsCents()) -
                                     DecimalCents(summary.monthlyBudgetCents);
        screen.leftForSavings = formatMoney(savings);
        screen.savingsNegative = savings.isNegative();
    }

    for (const BudgetMonthCategory &category : summary.categories)
        screen.categories.append(monthRow(model_.budgets().at(category.budgetIndex), category, today));
    if (summary.hasMonthlyBudget) {
        screen.notAssigned = formatMoney(DecimalCents(std::abs(summary.notAssignedCents)));
        screen.overAssigned = summary.notAssignedCents < 0;
    }
    return screen;
}

MonthPlanForm BudgetController::monthPlanForm() const {
    const IncomeForm saved = incomeForm();
    MonthPlanForm form;
    form.source = saved.monthlyIncome.isEmpty() ? MoneySource::Allowance : MoneySource::Income;
    form.monthlyIncome = saved.monthlyIncome;
    form.bills = saved.bills;
    if (model_.monthlyBudgetCents()) form.monthlyBudget = plainDollars(*model_.monthlyBudgetCents());
    return form;
}

bool BudgetController::saveMonthPlan(const MonthPlanEntry &entry) {
    QString error;
    const auto parsed = parseMonthPlan(entry, &error);
    // Both changes go onto a copy first, so a rejected budget leaves the income and bills alone.
    BudgetModel next = model_;
    const bool saved = parsed && next.setIncomePlan(parsed->plan, &error) &&
                       next.setMonthlyBudgetCents(parsed->monthlyBudgetCents, &error);
    if (!saved) return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Monthly plan saved.");
    if (auto decision = decidePlanChange(model_, next, message))
        return askDecision(std::move(*decision));
    model_ = std::move(next);
    return commitAndShow(true, {}, message);
}

QString BudgetController::monthPlanSavings(const QString &incomeText,
                                           const QVector<BillEntry> &bills,
                                           const QString &monthlyBudgetText) const {
    if (incomeText.trimmed().isEmpty() || monthlyBudgetText.trimmed().isEmpty()) return {};
    const auto income = BudgetModel::parseWholeCents(incomeText, QString(), nullptr);
    const auto budget = BudgetModel::parseWholeCents(monthlyBudgetText, QString(), nullptr);
    const auto billsCents = billsTotalCents(bills);
    if (!income || !budget || !billsCents) return {};

    const DecimalCents savings = DecimalCents(*income) - *billsCents - DecimalCents(*budget);
    if (savings.isNegative())
        return QStringLiteral("That's %1 more than you have after bills.")
            .arg(formatMoney(DecimalCents() - savings));
    return QStringLiteral("You'd save %1 a month.").arg(formatMoney(savings));
}

QString BudgetController::suggestedMonthlyBudget(const QString &incomeText,
                                                 const QVector<BillEntry> &bills) const {
    const auto income = BudgetModel::parseWholeCents(incomeText, QString(), nullptr);
    const auto billsCents = billsTotalCents(bills);
    if (!income || !billsCents) return {};
    const DecimalCents left = DecimalCents(*income) - *billsCents;
    // At most the income, so it fits qint64 once it is known to be positive.
    if (left <= DecimalCents()) return {};
    return plainDollars(left.toString().toLongLong());
}
