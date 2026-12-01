#include "BudgetController.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DecimalCents.h"

#include <QLocale>

#include <algorithm>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>

namespace {
// Exact dollars from exact cents: "$1,234.50", "$12.345", "-$0.005". Shifting the
// decimal point in digits keeps fractions of a cent that a double would round.
QString formatMoney(const DecimalCents &cents) {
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

QString formatDate(const QDate &date) {
    return date.toString(QStringLiteral("MMM d, yyyy"));
}

QString formatPeriod(const Budget &budget) {
    return formatDate(budget.startDate) + QStringLiteral(" to ") + formatDate(budget.endDate);
}

ExpenseRow formatExpense(const Expense &expense) {
    return {formatDate(expense.date), formatMoney(expense.amountCents),
            expense.category.isEmpty() ? QStringLiteral("Uncategorized") : expense.category};
}

bool matchesBudget(const Expense &expense, const Budget &budget) {
    return expense.date >= budget.startDate && expense.date <= budget.endDate &&
           expense.category.compare(budget.category, Qt::CaseInsensitive) == 0;
}

constexpr int kChartMonths = 6;

// Averages and daily rates are display-only, so they use rounded currency like Per day.
QString roundedMoney(double dollars) {
    return QLocale(QLocale::English, QLocale::UnitedStates).toCurrencyString(dollars);
}

double toDollars(const DecimalCents &cents) {
    return cents.toString().toDouble() / 100.0;
}

// Bar height only. A bar with any spending stays visible.
int scaledBarPercent(const DecimalCents &total, const DecimalCents &largest) {
    if (total == 0) return 0;
    if (total == largest) return 100;
    const double share = total.toString().toDouble() / largest.toString().toDouble();
    return qBound(1, static_cast<int>(100.0 * share), 99);
}

// Called only for an active budget, so today is inside its dates.
QString dailyPace(const Budget &budget, const DecimalCents &spent, const QDate &today) {
    const qint64 daysSoFar = budget.startDate.daysTo(today) + 1;
    const qint64 daysLeft = today.daysTo(budget.endDate) + 1;
    const QString pace = QStringLiteral("%1/day planned, %2/day so far")
                             .arg(roundedMoney(budget.amountPerDay()),
                                  roundedMoney(toDollars(spent) / daysSoFar));
    const DecimalCents limit(budget.amountCents);
    if (spent >= limit) return pace + QStringLiteral(", nothing left to spend");
    const QString period = daysLeft == 1 ? QStringLiteral("today")
                                         : QStringLiteral("%1 days").arg(daysLeft);
    return pace + QStringLiteral(", %1/day left for %2")
                      .arg(roundedMoney(toDollars(limit - spent) / daysLeft), period);
}

QString monthChange(const DecimalCents &current, const DecimalCents &previous,
                    const QString &previousName, const QString &currentName, int *trend) {
    *trend = 0;
    if (previous == 0) {
        return current == 0
            ? QStringLiteral("No spending in %1 or %2").arg(previousName, currentName)
            : QStringLiteral("No spending in %1 to compare").arg(previousName);
    }
    if (current == previous) return QStringLiteral("Same as %1").arg(previousName);

    const bool up = current > previous;
    *trend = up ? 1 : -1;
    const DecimalCents difference = up ? current - previous : previous - current;
    const int percent = qRound(100.0 * toDollars(difference) / toDollars(previous));
    const QString percentText = percent < 1 ? QStringLiteral("less than 1%")
                                            : QStringLiteral("%1%").arg(percent);
    return QStringLiteral("%1 %2 (%3) from %4")
        .arg(up ? QStringLiteral("Up") : QStringLiteral("Down"), formatMoney(difference),
             percentText, previousName);
}

int spendingPercent(const DecimalCents &spent, qint64 limit) {
    if (spent == 0) return 0;
    if (spent >= DecimalCents(limit)) return 100;
    // Only the progress bar uses an approximation. Amounts and overspending stay exact.
    return qMin(99, static_cast<int>(100.0 * spent.toString().toDouble() / limit));
}
}

BudgetController::BudgetController(BudgetModel &model) : model_(model) {}

void BudgetController::setDisplay(BudgetDisplay *display) {
    display_ = display;
    if (display_) display_->showScreen(screen());
}

void BudgetController::setStore(BudgetStore *store) { store_ = store; }

bool BudgetController::loadSaved() {
    // The pending indices point into the model this load replaces.
    pending_.reset();
    pendingDelete_.reset();
    if (!store_) return true;
    QString error;
    if (!store_->load(model_, &error)) {
        if (display_)
            display_->showMessage(QStringLiteral("Saved data could not be loaded: ") + error, true);
        return false;
    }
    if (display_) display_->showScreen(screen());
    return true;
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
    const auto budgetOrder = shownBudgetOrder();
    const auto &budgets = model_.budgets();
    QVector<int> activeRows;
    for (int row = 0; row < budgetOrder.size(); ++row) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        result.budgets.append({budget.category, formatMoney(DecimalCents(budget.amountCents)),
                               formatPeriod(budget),
                               usEnglish.toCurrencyString(budget.amountPerDay())});
        if (budget.startDate <= today && today <= budget.endDate) activeRows.append(row);
    }
    std::stable_sort(activeRows.begin(), activeRows.end(), [&](int left, int right) {
        return budgets.at(budgetOrder.at(left)).endDate < budgets.at(budgetOrder.at(right)).endDate;
    });
    for (int row : activeRows) {
        const Budget &budget = budgets.at(budgetOrder.at(row));
        DecimalCents spent;
        for (const Expense &expense : model_.expenses()) {
            if (matchesBudget(expense, budget)) spent = spent + expense.amountCents;
        }
        const DecimalCents limit(budget.amountCents);
        const bool overBudget = spent > limit;
        const auto balance = overBudget ? spent - limit : limit - spent;
        const QString endDate = budget.endDate.year() == today.year()
            ? budget.endDate.toString(QStringLiteral("MMM d")) : formatDate(budget.endDate);
        result.activeBudgets.append({
            row, budget.category, QStringLiteral("Ends %1").arg(endDate),
            QStringLiteral("%1 of %2 spent").arg(formatMoney(spent), formatMoney(limit)),
            (overBudget ? QStringLiteral("%1 over") : QStringLiteral("%1 left")).arg(formatMoney(balance)),
            spendingPercent(spent, budget.amountCents), overBudget,
            dailyPace(budget, spent, today),
        });
    }

    for (qsizetype index : shownExpenseOrder())
        result.expenses.append(formatExpense(model_.expenses().at(index)));

    const QDate thisMonth(today.year(), today.month(), 1);
    QVector<DecimalCents> monthTotals(kChartMonths);
    for (const Expense &expense : model_.expenses()) {
        const int monthsAgo = (thisMonth.year() - expense.date.year()) * 12 +
                              thisMonth.month() - expense.date.month();
        if (monthsAgo < 0 || monthsAgo >= kChartMonths) continue;
        DecimalCents &total = monthTotals[kChartMonths - 1 - monthsAgo];
        total = total + expense.amountCents;
    }
    const DecimalCents largest = *std::max_element(monthTotals.begin(), monthTotals.end());
    for (int index = 0; index < kChartMonths; ++index) {
        const QDate month = thisMonth.addMonths(index - (kChartMonths - 1));
        result.months.append({month.toString(QStringLiteral("MMM")),
                              month.toString(QStringLiteral("MMMM yyyy")),
                              formatMoney(monthTotals.at(index)),
                              scaledBarPercent(monthTotals.at(index), largest)});
    }

    // Days of this month. A later day has no total unless an expense is already dated then.
    QVector<DecimalCents> dayTotals(thisMonth.daysInMonth());
    struct CategoryTotal {
        QString category;
        DecimalCents total;
    };
    QVector<CategoryTotal> categoryTotals;
    for (const Expense &expense : model_.expenses()) {
        if (expense.date < thisMonth || expense.date >= thisMonth.addMonths(1)) continue;
        DecimalCents &dayTotal = dayTotals[expense.date.day() - 1];
        dayTotal = dayTotal + expense.amountCents;

        const QString category = expense.category.isEmpty() ? QStringLiteral("Uncategorized")
                                                            : expense.category;
        auto found = std::find_if(categoryTotals.begin(), categoryTotals.end(),
                                  [&category](const CategoryTotal &existing) {
            return existing.category.compare(category, Qt::CaseInsensitive) == 0;
        });
        if (found == categoryTotals.end()) categoryTotals.append({category, expense.amountCents});
        else found->total = found->total + expense.amountCents;
    }
    const DecimalCents largestDay = *std::max_element(dayTotals.begin(), dayTotals.end());
    for (int day = 1; day <= dayTotals.size(); ++day) {
        const QDate date(thisMonth.year(), thisMonth.month(), day);
        const DecimalCents &total = dayTotals.at(day - 1);
        result.days.append({QString::number(day), formatDate(date),
                            date <= today || total != 0 ? formatMoney(total) : QString(),
                            scaledBarPercent(total, largestDay)});
    }

    const DecimalCents &spentThisMonth = monthTotals.last();
    std::sort(categoryTotals.begin(), categoryTotals.end(),
              [](const CategoryTotal &left, const CategoryTotal &right) {
        if (left.total != right.total) return left.total > right.total;
        return left.category.compare(right.category, Qt::CaseInsensitive) < 0;
    });
    for (const CategoryTotal &category : categoryTotals) {
        const int share = spentThisMonth == 0
            ? 0 : qRound(100.0 * toDollars(category.total) / toDollars(spentThisMonth));
        result.categories.append({category.category, formatMoney(category.total),
                                  QStringLiteral("%1%").arg(share), share});
    }

    SpendingSummary &summary = result.summary;
    const QDate lastMonth = thisMonth.addMonths(-1);
    summary.monthName = thisMonth.toString(QStringLiteral("MMMM"));
    summary.thisMonth = formatMoney(spentThisMonth);
    summary.change = monthChange(spentThisMonth, monthTotals.at(kChartMonths - 2),
                                 lastMonth.toString(QStringLiteral("MMMM")), summary.monthName,
                                 &summary.trend);
    summary.dailyAverage = roundedMoney(toDollars(spentThisMonth) / today.day());

    // Months before the first spending are left out so they do not pull the average down.
    const auto firstSpending = std::find_if(monthTotals.begin(), monthTotals.end(),
                                            [](const DecimalCents &total) { return total != 0; });
    const int monthsCounted = static_cast<int>(monthTotals.end() - firstSpending);
    if (monthsCounted == 0) {
        summary.monthlyAverage = formatMoney(DecimalCents());
        summary.averageNote = QStringLiteral("No spending in the last %1 months").arg(kChartMonths);
    } else {
        DecimalCents counted;
        for (auto total = firstSpending; total != monthTotals.end(); ++total)
            counted = counted + *total;
        summary.monthlyAverage = roundedMoney(toDollars(counted) / monthsCounted);
        summary.averageNote = monthsCounted == 1
            ? QStringLiteral("This month only")
            : QStringLiteral("Over the last %1 months").arg(monthsCounted);
    }

    if (result.categories.isEmpty()) {
        summary.topCategory = QStringLiteral("None yet");
    } else {
        const CategoryRow &top = result.categories.first();
        summary.topCategory = top.category;
        summary.topCategoryTotal = QStringLiteral("%1, %2 of %3").arg(top.total, top.share,
                                                                       summary.monthName);
    }
    return result;
}

std::optional<BudgetDetails> BudgetController::budgetDetails(int shownRow) const {
    const auto order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;

    const Budget &budget = model_.budgets().at(order.at(shownRow));
    BudgetDetails details{budget.category, formatPeriod(budget), QString(), {}};
    DecimalCents totalSpent;
    for (qsizetype index : shownExpenseOrder()) {
        const Expense &expense = model_.expenses().at(index);
        if (!matchesBudget(expense, budget)) continue;
        details.expenses.append(formatExpense(expense));
        totalSpent = totalSpent + expense.amountCents;
    }
    details.totalSpent = formatMoney(totalSpent);
    return details;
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
    const bool added =
        cents && model_.addBudget({category, *cents, startDate, endDate}, &error, &conflictIndex);
    if (conflictIndex < 0) return commitAndShow(added, error, QStringLiteral("Budget added."));

    // Nothing changed, so nothing is saved; the display's answer decides what happens next.
    // Only one question is open at a time, so this one replaces a pending delete.
    pendingDelete_.reset();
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
        const bool replaced = model_.replaceBudget(
            pending->conflictIndex,
            {pending->category, pending->amountCents, pending->startDate, pending->endDate},
            &error);
        return commitAndShow(replaced, error, QStringLiteral("Budget updated."));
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
    const bool updated = cents && model_.updateBudgetAmount(row, *cents, &error);
    return commitAndShow(updated, error, QStringLiteral("Budget amount updated."));
}

bool BudgetController::addExpense(const QString &amountText, const QDate &date,
                                  const QString &category) {
    QString error;
    const bool saved = model_.addExpense(amountText, date, category, &error);
    return commitAndShow(saved, error, QStringLiteral("Expense saved."));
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
            return std::tie(item.category, item.amountCents, item.startDate, item.endDate);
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
                             DecimalCents(budget.amountCents).toString(), budget.startDate,
                             budget.endDate};
    }
    if (index < 0 || index >= model_.expenses().size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(index);
    return PendingDelete{kind, index, expense.category, expense.amountCents.toString(),
                         expense.date, QDate()};
}

// Nothing changes until the display's answer comes back through resolveDelete.
bool BudgetController::askDelete(const PendingDelete &candidate, const QString &question) {
    // Only one question is open at a time, so this one replaces a pending duplicate question.
    pending_.reset();
    pendingDelete_ = candidate;
    if (display_) display_->askDeleteConfirmation(question);
    return true;
}

// On success, saves the change, then shows the new screen and a confirmation, or the save
// error. A failed save does not undo the change, so the action still succeeds. On failure,
// nothing is saved and only the error is shown.
bool BudgetController::commitAndShow(bool succeeded, const QString &error,
                              const QString &successMessage) {
    // Every action ends here, and any action ends a pending question.
    pending_.reset();
    pendingDelete_.reset();
    if (!succeeded) {
        if (display_) display_->showMessage(error, true);
        return false;
    }
    QString saveError;
    const bool saved = !store_ || store_->save(model_, &saveError);
    if (display_) {
        display_->showScreen(screen());
        if (saved)
            display_->showMessage(successMessage, false);
        else
            display_->showMessage(QStringLiteral("Your change was not saved: ") + saveError, true);
    }
    return true;
}
