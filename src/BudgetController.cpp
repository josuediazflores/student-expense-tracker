#include "BudgetController.h"

#include "BudgetDecisions.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "BudgetSummary.h"
#include "CategoryRules.h"
#include "ControllerFormat.h"
#include "CsvImport.h"
#include "DecimalCents.h"
#include "DiningPresets.h"
#include "ExpenseAmountFilter.h"
#include "PlaidImport.h"
#include "SpendingReport.h"

#include <QFile>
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

namespace ControllerFormat {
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

QString weekdayDate(const QDate &date) {
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(date, QStringLiteral("ddd, MMM d"));
}

QString monthDay(const QDate &date) {
    return QLocale(QLocale::English, QLocale::UnitedStates).toString(date, QStringLiteral("MMM d"));
}

// The helper under the quarter money, on the Budgets card's prompt and in the quarter sheet.
const QString kQuarterHelp = QStringLiteral(
    "Your financial aid refund, your allowance, or the most you want to spend this quarter. "
    "Bills come out of it, and the rest is spread over the quarter's weeks.");

QString points(qint64 cents) {
    return formatMoney(DecimalCents(cents)).remove(QLatin1Char('$'));
}

std::optional<qsizetype> currentDiningQuarter(const QVector<DiningQuarter> &quarters,
                                              const QDate &today) {
    std::optional<qsizetype> ended, upcoming;
    for (qsizetype i = 0; i < quarters.size(); ++i) {
        const DiningQuarter &q = quarters.at(i);
        if (q.start <= today && today <= q.end) return i;
        if (q.end < today && (!ended || q.end > quarters.at(*ended).end)) ended = i;
        if (q.start > today && (!upcoming || q.start < quarters.at(*upcoming).start)) upcoming = i;
    }
    // An upcoming quarter beats an ended one, so a student who set up Winter sees it during the break.
    return upcoming ? upcoming : ended;
}

BudgetStatus budgetStatusOf(DiningStatus status) {
    switch (status) {
    case DiningStatus::OnTrack: return BudgetStatus::OnTrack;
    case DiningStatus::Watch: return BudgetStatus::Watch;
    case DiningStatus::Over: return BudgetStatus::Over;
    }
    return BudgetStatus::OnTrack;
}

QString statusText(BudgetStatus status) {
    switch (status) {
    case BudgetStatus::OnTrack: return QStringLiteral("On track");
    case BudgetStatus::Watch: return QStringLiteral("Watch");
    case BudgetStatus::Over: return QStringLiteral("Over");
    }
    return QString();
}
}  // namespace ControllerFormat

using namespace ControllerFormat;

namespace {
constexpr int kDiningRecentCount = 10;
const QString kSubscriptionCancelled = QStringLiteral("%1 cancelled. Past charges stay in Expenses.");

// The subscription an expense is a charge of: the one named like it, ignoring case (active names
// are unique that way), or -1.
qsizetype subscriptionChargedBy(const BudgetModel &model, const Expense &expense) {
    if (expense.name.isEmpty()) return -1;
    for (qsizetype i = 0; i < model.subscriptions().size(); ++i)
        if (model.subscriptions().at(i).name.compare(expense.name, Qt::CaseInsensitive) == 0) return i;
    return -1;
}

// Charges the subscription at index for every month due on or before today. Returns how many
// charges it added, or nothing with the reason in *error.
std::optional<int> chargeDue(BudgetModel &model, qsizetype index, const QDate &today,
                             QString *error) {
    int added = 0;
    while (nextSubscriptionCharge(model.subscriptions().at(index)) <= today) {
        if (!model.chargeSubscription(index, error)) return std::nullopt;
        ++added;
    }
    return added;
}

static_assert(static_cast<int>(PaidWith::Card) == static_cast<int>(ExpensePayment::Card) &&
              static_cast<int>(PaidWith::DiningPoints) == static_cast<int>(ExpensePayment::DiningPoints) &&
              static_cast<int>(PaidWith::DiningPlus) == static_cast<int>(ExpensePayment::DiningPlus));

// The display's entry types mirror the Model's kinds one to one.
static_assert(static_cast<int>(DiningEntryType::Purchase) == static_cast<int>(DiningEntryKind::Purchase) &&
              static_cast<int>(DiningEntryType::BalanceUpdate) == static_cast<int>(DiningEntryKind::BalanceUpdate) &&
              static_cast<int>(DiningEntryType::DiningPlusTopUp) == static_cast<int>(DiningEntryKind::DiningPlusTopUp));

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

// For each dining entry (same index), the card expense its top-up saved in Dining points, or -1.
QVector<qsizetype> topUpLinks(const BudgetModel &model) {
    return diningTopUpLinks(model.diningEntries(), model.expenses(), kDiningPointsCategory);
}

// Rule 2: an expense in Dining points is paid with points, or Dining Plus when chosen; any
// other is paid by card.
ExpensePayment paymentFor(const QString &category, bool diningPlus) {
    if (category.trimmed() != kDiningPointsCategory) return ExpensePayment::Card;
    return diningPlus ? ExpensePayment::DiningPlus : ExpensePayment::DiningPoints;
}

// The model's prepaid expenses in expense order: diningLedger() lists one Purchase for each,
// after the dining entries.
QVector<qsizetype> prepaidExpenses(const BudgetModel &model) {
    QVector<qsizetype> indices;
    for (qsizetype i = 0; i < model.expenses().size(); ++i)
        if (!countsAsSpending(model.expenses().at(i))) indices.append(i);
    return indices;
}

// The quarter holding date, or nothing.
const DiningQuarter *quarterHolding(const BudgetModel &model, const QDate &date) {
    for (const DiningQuarter &q : model.diningQuarters())
        if (q.start <= date && date <= q.end) return &q;
    return nullptr;
}

// A wallet's balance at the end of date from these ledger entries: Dining Plus overall, Resident
// in the quarter holding date (nothing when no quarter holds it).
std::optional<qint64> balanceAtEndOf(const BudgetModel &model, const QVector<DiningEntry> &ledger,
                                     bool diningPlus, const QDate &date) {
    if (diningPlus) return diningPlusBalanceCents(ledger, date);
    const DiningQuarter *q = quarterHolding(model, date);
    if (!q) return std::nullopt;
    return diningBalanceCents(*q, ledger, date);
}

// Why an entry on this date is refused, or empty when it may be saved. Dining Plus never
// expires, so only Resident entries need a quarter.
QString diningDateProblem(const BudgetModel &model, bool diningPlus, const QDate &date) {
    if (diningPlus) return QString();
    if (model.diningQuarters().isEmpty()) return QStringLiteral("Set up your quarter first.");
    if (quarterHolding(model, date)) return QString();
    return QStringLiteral("That date is outside your quarter.");
}

qint64 wholePoints(qint64 cents) { return qRound64(static_cast<double>(cents) / 100.0); }

const QString kEditFromExpense = QStringLiteral("Edit this purchase from its expense.");

// What a saved prepaid expense leaves: " 2,517.00 points left." or " 45.00 left in Dining
// Plus.", at the end of its date. Empty for a card expense or points outside every quarter.
QString balanceSentence(const BudgetModel &model, qsizetype index) {
    const Expense &expense = model.expenses().at(index);
    if (countsAsSpending(expense)) return QString();
    const bool diningPlus = expense.paidWith == ExpensePayment::DiningPlus;
    const std::optional<qint64> balance =
        balanceAtEndOf(model, model.diningLedger(), diningPlus, expense.date);
    if (!balance) return QString();
    return diningPlus ? QStringLiteral(" %1 left in Dining Plus.").arg(points(*balance))
                      : QStringLiteral(" %1 points left.").arg(points(*balance));
}

// The adjustment that makes a wallet's balance at the end of date read the typed points,
// measured on these ledger entries. A Resident one needs a quarter holding date.
std::optional<DiningEntry> balanceAdjustment(const BudgetModel &model,
                                             const QVector<DiningEntry> &ledger,
                                             const QString &pointsText, const QDate &date,
                                             bool diningPlus, QString *error) {
    *error = diningDateProblem(model, diningPlus, date);
    if (!error->isEmpty()) return std::nullopt;
    const std::optional<qint64> typed =
        BudgetModel::parseWholeCents(pointsText, QStringLiteral("Points"), error);
    if (!typed) return std::nullopt;
    const qint64 before = *balanceAtEndOf(model, ledger, diningPlus, date);
    return DiningEntry{diningPlus ? DiningWallet::DiningPlus : DiningWallet::Resident,
                       DiningEntryKind::Adjustment, date, *typed - before, QString()};
}

// "152 points", "1 point".
QString pointCount(qint64 whole) {
    const QString number = QLocale(QLocale::English, QLocale::UnitedStates).toString(whole);
    return whole == 1 ? QStringLiteral("1 point") : number + QStringLiteral(" points");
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

// A bill's typed due day: empty is none, otherwise a whole number from 1 to 31. False, with
// the error set, for anything else.
bool parseDueDay(const QString &text, const QString &billName, std::optional<int> *dueDay,
                 QString *error) {
    const QString trimmed = text.trimmed();
    dueDay->reset();
    if (trimmed.isEmpty()) return true;
    bool isNumber = false;
    const int day = trimmed.toInt(&isNumber);
    if (!isNumber || day < 1 || day > 31) {
        *error = QStringLiteral("Enter a due day from 1 to 31 for %1.").arg(billName);
        return false;
    }
    *dueDay = day;
    return true;
}
}  // namespace

namespace ControllerFormat {
QString leftToBudgetLine(const DecimalCents &left, const QString &suffix) {
    if (left.isNegative())
        return QStringLiteral("%1 over your monthly money").arg(formatMoney(DecimalCents() - left));
    return QStringLiteral("%1 left to budget").arg(formatMoney(left)) + suffix;
}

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
}  // namespace ControllerFormat

BudgetController::BudgetController(BudgetModel &model) : model_(model) {}

BudgetController::~BudgetController() = default;

void BudgetController::setDisplay(BudgetDisplay *display) {
    display_ = display;
    if (display_) display_->showScreen(screen());
}

void BudgetController::setStore(BudgetStore *store) { store_ = store; }

bool BudgetController::loadSaved() { return loadSaved(QDate::currentDate()); }

bool BudgetController::loadSaved(const QDate &today) {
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
    postDueSubscriptions(today);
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
        if (plan->monthlyMoneyCents) {
            const qint64 income = *plan->monthlyMoneyCents;
            result.monthlyMoney = formatMoney(DecimalCents(income));
            // Both are non-negative qint64, so the difference cannot overflow.
            result.leftAfterBills = formatMoney(DecimalCents(income - bills));
            result.billsExceedMoney = bills > income;

            const DecimalCents left =
                *buildBudgetMonth(model_, today.year(), today.month(), today).leftToBudgetCents;
            result.leftToBudget = formatMoney(left);
            result.leftToBudgetLine = leftToBudgetLine(left, QStringLiteral(" this month"));
            result.leftToBudgetNegative = left.isNegative();

            // What is left of this month's money after bills and this month's spending,
            // since both repeat every month. The budget totals above stay as they are.
            DecimalCents monthSpent;
            for (const Expense &expense : model_.expenses()) {
                if (countsAsSpending(expense) && expense.date.year() == today.year() &&
                    expense.date.month() == today.month())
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
    return newestFirst(model_.expenses());
}

QVector<qsizetype> BudgetController::shownDiningOrder() const {
    // Newest date first. On the same date a balance update comes first, since it is the
    // wallet's balance at the end of that day; otherwise the later entry first.
    const QVector<DiningEntry> ledger = model_.diningLedger();
    QVector<qsizetype> order(ledger.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&ledger](qsizetype a, qsizetype b) {
        const DiningEntry &first = ledger.at(a);
        const DiningEntry &second = ledger.at(b);
        if (first.date != second.date) return first.date > second.date;
        const bool firstUpdate = first.kind == DiningEntryKind::Adjustment;
        const bool secondUpdate = second.kind == DiningEntryKind::Adjustment;
        return firstUpdate != secondUpdate ? firstUpdate : a > b;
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
        auto decision = decideBudgetChange(model_, next, pending->conflictIndex, message);
        return saveOrAsk(std::move(next), std::move(decision), message);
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
    auto decision = decideBudgetChange(model_, next, row, message);
    return saveOrAsk(std::move(next), std::move(decision), message);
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
    auto decision = decideBudgetChange(model_, next, index, message);
    return saveOrAsk(std::move(next), std::move(decision), message);
}

bool BudgetController::addExpense(const QString &amountText, const QDate &date,
                                  const QString &category, const QStringList &tags,
                                  const QString &name, bool diningPlus) {
    QString error;
    BudgetModel next = model_;
    if (!next.addExpense(amountText, date, category, tags, name, QString(), &error) ||
        !next.setExpensePayment(next.expenses().size() - 1, paymentFor(category, diningPlus),
                                &error))
        return commitAndShow(false, error, {});
    const qsizetype index = next.expenses().size() - 1;
    const QString message = QStringLiteral("Expense saved.") + balanceSentence(next, index);
    return saveExpenseChange(std::move(next), index, message);
}

bool BudgetController::hasDiningPlus() const {
    const QVector<DiningEntry> &entries = model_.diningEntries();
    return std::any_of(entries.cbegin(), entries.cend(), [](const DiningEntry &e) {
        return e.wallet == DiningWallet::DiningPlus;
    });
}

std::optional<ExpenseForm> BudgetController::expenseForm(int shownRow) const {
    const auto order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(order.at(shownRow));
    const qsizetype subscription = subscriptionChargedBy(model_, expense);
    return ExpenseForm{expense.amountCents.toDollarsString(), expense.date, expense.category,
                       expense.tags, expense.name, expense.note,
                       subscription >= 0 ? model_.subscriptions().at(subscription).name : QString(),
                       static_cast<PaidWith>(expense.paidWith)};
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category) {
    const auto form = expenseForm(shownRow);
    return updateExpense(shownRow, amountText, date, category, form ? form->tags : QStringList{});
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags) {
    const auto form = expenseForm(shownRow);
    return updateExpense(shownRow, amountText, date, category, tags,
                         form ? form->name : QString(), form ? form->note : QString());
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags,
                                     const QString &name) {
    const auto form = expenseForm(shownRow);
    return updateExpense(shownRow, amountText, date, category, tags, name,
                         form ? form->note : QString());
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags,
                                     const QString &name, const QString &note) {
    const auto form = expenseForm(shownRow);
    return updateExpense(shownRow, amountText, date, category, tags, name, note,
                         form && form->paidWith == PaidWith::DiningPlus);
}

bool BudgetController::updateExpense(int shownRow, const QString &amountText, const QDate &date,
                                     const QString &category, const QStringList &tags,
                                     const QString &name, const QString &note, bool diningPlus) {
    const auto order = shownExpenseOrder();
    const qsizetype index = shownRow >= 0 && shownRow < order.size() ? order.at(shownRow) : -1;
    // The Add money expense keeps its card payment while it stays linked to its top-up.
    const bool addMoneyExpense = topUpLinks(model_).contains(index);
    // An edit that keeps a card expense's category keeps it card (a note, name or tag edit never
    // moves money); a prepaid expense may still switch wallet.
    const bool inRange = index >= 0 && index < model_.expenses().size();
    const bool keepsCard = inRange &&
                           model_.expenses().at(index).paidWith == ExpensePayment::Card &&
                           model_.expenses().at(index).category.compare(
                               category.trimmed(), Qt::CaseInsensitive) == 0;
    QString error;
    BudgetModel next = model_;
    // Card first, so the amount rules are the card ones until the new payment is set.
    if (!next.setExpensePayment(index, ExpensePayment::Card, &error) ||
        !next.replaceExpense(index, amountText, date, category, tags, name, note, &error))
        return commitAndShow(false, error, {});
    const ExpensePayment paidWith = keepsCard || (addMoneyExpense && topUpLinks(next).contains(index))
                                        ? ExpensePayment::Card
                                        : paymentFor(category, diningPlus);
    if (!next.setExpensePayment(index, paidWith, &error)) return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Expense updated.") + balanceSentence(next, index);
    return saveExpenseChange(std::move(next), index, message);
}

bool BudgetController::saveOrAsk(BudgetModel next, std::optional<BudgetDecision> decision,
                                 const QString &message) {
    if (decision) return askDecision(std::move(*decision));
    model_ = std::move(next);
    return commitAndShow(true, {}, message);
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
    if (plan->monthlyMoneyCents) form.monthlyMoney = plainDollars(*plan->monthlyMoneyCents);
    for (const FixedBill &bill : plan->bills)
        form.bills.append({bill.name, plainDollars(bill.amountCents),
                           bill.dueDay ? QString::number(*bill.dueDay) : QString()});
    return form;
}

bool BudgetController::saveIncomePlan(const QString &incomeText,
                                      const QVector<BillEntry> &bills) {
    QString error;
    IncomePlan plan;
    bool parsed = true;
    if (!incomeText.trimmed().isEmpty()) {
        const auto income =
            BudgetModel::parseWholeCents(incomeText, QStringLiteral("Monthly money"), &error);
        parsed = income.has_value();
        if (income) plan.monthlyMoneyCents = *income;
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
        std::optional<int> dueDay;
        parsed = cents.has_value() && parseDueDay(entry.dueDay, name, &dueDay, &error);
        if (parsed) plan.bills.append({name, *cents, dueDay});
    }
    BudgetModel next = model_;
    if (!parsed || !next.setIncomePlan(plan, &error)) return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Income and bills saved.");
    auto decision = decidePlanChange(model_, next, message);
    return saveOrAsk(std::move(next), std::move(decision), message);
}

bool BudgetController::skipIncomeSetup() {
    QString error;
    const bool saved = model_.setIncomePlan(IncomePlan{}, &error);
    return commitAndShow(saved, error,
                         QStringLiteral("Skipped. You can add your monthly money and bills from "
                                        "Budgets anytime."));
}

bool BudgetController::requestDeleteBudget(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownBudgetOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose a budget to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const Budget &budget = model_.budgets().at(index);
    return askDelete(*deleteCandidate(PendingDelete::Kind::Budget, index),
                     {QStringLiteral("Delete the %1 budget of %2 for %3 to %4?")
                          .arg(budget.category, formatMoney(DecimalCents(budget.amountCents)),
                               formatDate(budget.startDate), formatDate(budget.endDate))});
}

bool BudgetController::requestDeleteExpense(int shownRow) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownExpenseOrder();
    if (shownRow < 0 || shownRow >= order.size())
        return commitAndShow(false, QStringLiteral("Choose an expense to delete."), QString());

    const qsizetype index = order.at(shownRow);
    const PendingDelete candidate = *deleteCandidate(PendingDelete::Kind::Expense, index);
    const qsizetype linkedEntry = topUpLinks(model_).indexOf(index);
    if (linkedEntry >= 0) {
        return askDelete(candidate,
                         {QStringLiteral("This expense added %1 to Dining Plus. Take it off your "
                                         "Dining Plus balance too?")
                              .arg(points(model_.diningEntries().at(linkedEntry).cents)),
                          QStringLiteral("Delete both"), QStringLiteral("Delete expense only")});
    }
    const Expense &expense = model_.expenses().at(index);
    return askDelete(candidate,
                     {QStringLiteral("Delete the %1 expense of %2 on %3?")
                          .arg(expense.category.isEmpty() ? QStringLiteral("uncategorized")
                                                          : expense.category,
                               formatMoney(expense.amountCents), formatDate(expense.date))});
}

bool BudgetController::requestDeleteDiningEntry(int row) {
    if (pendingDelete_) return false;  // the first question stays the one being answered
    const QVector<qsizetype> order = shownDiningOrder();
    if (row < 0 || row >= order.size())
        return commitAndShow(false, QStringLiteral("Choose a dining entry to delete."), QString());

    const qsizetype index = order.at(row);
    if (index >= model_.diningEntries().size())
        return commitAndShow(false, kEditFromExpense, QString());
    const PendingDelete candidate = *deleteCandidate(PendingDelete::Kind::DiningEntry, index);
    if (topUpLinks(model_).at(index) >= 0) {
        return askDelete(candidate,
                         {QStringLiteral("This top-up also saved a %1 Dining Plus expense in "
                                         "Dining points. Delete that expense too?")
                              .arg(points(model_.diningEntries().at(index).cents)),
                          QStringLiteral("Delete both"), QStringLiteral("Delete top-up only")});
    }
    return askDelete(candidate, {QStringLiteral("Delete this dining entry?")});
}

bool BudgetController::resolveDelete(DeleteChoice choice) {
    const std::optional<PendingDelete> pending = std::exchange(pendingDelete_, std::nullopt);
    // A copy that no longer matches means the item moved, so deleting by index could
    // remove something the user never confirmed.
    const auto stillAtIndex = [this](const PendingDelete &named) {
        const auto fields = [](const PendingDelete &item) {
            return std::tie(item.category, item.amountCents, item.tags, item.startDate, item.endDate,
                            item.diningType);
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
    // The link is found again in the current model; entries and expenses are separate lists,
    // so removing one never moves the other.
    const QVector<qsizetype> links = topUpLinks(model_);
    const bool isExpense = pending->kind == PendingDelete::Kind::Expense;
    const qsizetype linked = choice != DeleteChoice::DeleteBoth ? -1
                             : isExpense                        ? links.indexOf(pending->index)
                                                                : links.at(pending->index);
    BudgetModel next = model_;
    const bool removed =
        isExpense ? next.removeExpense(pending->index, &error) &&
                        (linked < 0 || next.removeDiningEntry(linked, &error))
                  : next.removeDiningEntry(pending->index, &error) &&
                        (linked < 0 || next.removeExpense(linked, &error));
    if (removed) model_ = std::move(next);
    const QString message = linked >= 0 ? QStringLiteral("Top-up and expense deleted.")
                            : isExpense ? QStringLiteral("Expense deleted.")
                                        : QStringLiteral("Dining entry deleted.");
    return commitAndShow(removed, error, message);
}

std::optional<BudgetController::PendingDelete>
BudgetController::deleteCandidate(PendingDelete::Kind kind, qsizetype index) const {
    if (kind == PendingDelete::Kind::Budget) {
        if (index < 0 || index >= model_.budgets().size()) return std::nullopt;
        const Budget &budget = model_.budgets().at(index);
        return PendingDelete{kind, index, budget.category,
                             DecimalCents(budget.amountCents).toString(), {}, budget.startDate,
                             budget.endDate, QString()};
    }
    if (kind == PendingDelete::Kind::DiningEntry) {
        if (index < 0 || index >= model_.diningEntries().size()) return std::nullopt;
        const DiningEntry &entry = model_.diningEntries().at(index);
        return PendingDelete{kind, index, entry.place, QString::number(entry.cents), {}, entry.date,
                             QDate(),
                             QStringLiteral("%1/%2").arg(static_cast<int>(entry.wallet))
                                 .arg(static_cast<int>(entry.kind))};
    }
    if (index < 0 || index >= model_.expenses().size()) return std::nullopt;
    const Expense &expense = model_.expenses().at(index);
    return PendingDelete{kind, index, expense.category, expense.amountCents.toString(),
                         expense.tags, expense.date, QDate(), QString()};
}

// Nothing changes until the display's answer comes back through resolveDelete.
bool BudgetController::askDelete(const PendingDelete &candidate, const LinkedDeletePrompt &prompt) {
    // Only one question is open at a time, so this one replaces a pending duplicate question
    // or decision.
    pending_.reset();
    pendingDecision_.reset();
    pendingDelete_ = candidate;
    if (display_) {
        if (prompt.bothLabel.isEmpty())
            display_->askDeleteConfirmation(prompt.message);
        else
            display_->askLinkedDelete(prompt);
    }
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
void BudgetController::endPendingQuestions() {
    pending_.reset();
    pendingDelete_.reset();
    pendingDecision_.reset();
}

bool BudgetController::commitAndShow(bool succeeded, const QString &error,
                                     const QString &successMessage, bool successIsWarning) {
    // Every action ends here, and any action ends a pending question.
    endPendingQuestions();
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
    QString title;       // "December 2026", "Nov 29–Dec 5", "Q4 2026", "2026"
    QString shortTitle;  // "December", "Nov 29–Dec 5", "Q4", "2026"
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

// Use the same total for the percentage labels and the length of each category bar.
QVector<SpendingSlice> sliceRows(const QVector<CategorySpend> &rows) {
    QVector<DecimalCents> amounts;
    double total = 0;
    for (const CategorySpend &entry : rows) {
        amounts.append(entry.spend);
        total += dollarsAsDouble(entry.spend);
    }
    const QVector<int> percents = roundedPercents(amounts);
    QVector<SpendingSlice> slices;
    for (int i = 0; i < rows.size(); ++i) {
        const CategorySpend &entry = rows.at(i);
        const double value = dollarsAsDouble(entry.spend);
        slices.append({entry.category, formatMoney(entry.spend),
                       QStringLiteral("%1%").arg(percents.at(i)), value, entry.isBills, QString(),
                       total > 0 ? value / total : 0.0});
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

// What the totals card's rows mean, one sentence per fact that applies.
QString totalsNote(const std::optional<qint64> &monthlyMoneyCents, bool hasBills, bool includeBills) {
    QStringList sentences;
    if (monthlyMoneyCents)
        sentences << QStringLiteral("Monthly money is your %1 a month, shared out evenly by day.")
                         .arg(formatMoney(DecimalCents(*monthlyMoneyCents)));
    if (hasBills && includeBills)
        sentences << (monthlyMoneyCents ? QStringLiteral("Bills are your fixed bills, shared out the same way.")
                                        : QStringLiteral("Bills are your fixed bills, shared out evenly by day."));
    else if (hasBills)
        sentences << QStringLiteral("Bills are left out.");
    if (monthlyMoneyCents)
        sentences << (hasBills && includeBills ? QStringLiteral("Left is monthly money minus expenses and bills.")
                                               : QStringLiteral("Left is monthly money minus expenses."));
    return sentences.join(QLatin1Char(' '));
}

// Replaces the breakdown for an Average or vs. view. start is the period's first day, split
// its spending by category, and currentTotal that split added up.
void applyComparison(SpendingScreen &screen, const BudgetModel &model, const QDate &start,
                     bool includeBills, const QVector<CategorySpend> &split,
                     const DecimalCents &currentTotal) {
    QVector<CategorySpend> other;
    DecimalCents otherTotal;
    QString against;
    QString otherName;
    if (screen.compare == SpendingCompare::VsLastPeriod) {
        const QDate previousStart = shiftPeriod(screen.period, screen.anchor, -1);
        const QDate previousEnd = start.addDays(-1);
        against = periodTitles(screen.period, previousStart, previousEnd).title;
        otherName = against;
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
        otherName = QStringLiteral("Average ") + periodUnit(screen.period, 1);
        other = average.categories;
        otherTotal = average.total;  // the mean of period totals, not the rounded rows added up
    }

    screen.compareTotal = totalChangeText(currentTotal - otherTotal, against);
    screen.compareCurrentName = screen.title;
    screen.compareOtherName = otherName;
    screen.compareCurrentTotal = formatMoney(currentTotal);
    screen.compareOtherTotal = formatMoney(otherTotal);

    const QVector<CategoryChange> changes = compareSpending(split, other);
    QVector<CategorySpend> rows;
    // Both sides' bars share one scale: the largest amount on either side of any row.
    double largest = 0;
    for (const CategoryChange &change : changes) {
        rows.append({change.category, change.current, change.isBills});
        largest = qMax(largest, qMax(dollarsAsDouble(change.current), dollarsAsDouble(change.other)));
    }
    screen.slices = sliceRows(rows);
    for (int i = 0; i < changes.size(); ++i) {
        const CategoryChange &change = changes.at(i);
        SpendingSlice &slice = screen.slices[i];
        slice.change = change.isNew() ? QStringLiteral("New") : changeText(change.difference());
        slice.otherAmount = formatMoney(change.other);
        slice.fraction = largest > 0 ? dollarsAsDouble(change.current) / largest : 0.0;
        slice.otherFraction = largest > 0 ? dollarsAsDouble(change.other) / largest : 0.0;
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
    screen.hasIncome = plan && plan->monthlyMoneyCents.has_value();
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
    const bool billsIncluded = screen.hasBills && includeBills;
    const qint64 bills = billsIncluded ? spreadMonthly(plan->billsCents(), from, to) : 0;
    if (billsIncluded) screen.bills = formatMoney(DecimalCents(bills));
    screen.totalSpent = formatMoney(spend + DecimalCents(bills));
    if (screen.hasIncome) {
        screen.income = formatMoney(DecimalCents(income));
        const DecimalCents net = DecimalCents(income) - spend - DecimalCents(bills);
        screen.net = formatMoney(net);
        screen.netNegative = net.isNegative();
    }
    screen.totalsNote = totalsNote(screen.hasIncome ? plan->monthlyMoneyCents : std::nullopt,
                                   screen.hasBills, includeBills);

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

RulesScreen BudgetController::rulesScreen(const QString &search) const {
    RulesScreen screen;
    screen.categories = ruleCategories();
    screen.search = search.simplified();
    screen.userTotal = int(model_.rules().size());
    screen.builtInTotal = int(builtInCategoryRules().size());
    screen.userCollapsed = model_.yourRulesCollapsed();
    screen.builtInCollapsed = model_.builtInRulesCollapsed();
    for (int row = 0; row < model_.rules().size(); ++row) {
        const CategoryRule &rule = model_.rules().at(row);
        if (ruleMatchesSearch(rule.matchText, rule.category, screen.search))
            screen.userRules.append({rule.matchText, rule.category, false, true, row});
    }
    for (const CategoryRule &rule : builtInCategoryRules())
        if (ruleMatchesSearch(rule.matchText, rule.category, screen.search))
            screen.builtInRules.append(
                {rule.matchText, rule.category, true,
                 !containsIgnoringCase(model_.disabledBuiltInRules(), rule.matchText)});
    return screen;
}

bool BudgetController::setRulesSectionCollapsed(RulesSection section, bool collapsed) {
    const bool yours = section == RulesSection::Yours;
    if ((yours ? model_.yourRulesCollapsed() : model_.builtInRulesCollapsed()) == collapsed)
        return false;
    if (yours)
        model_.setYourRulesCollapsed(collapsed);
    else
        model_.setBuiltInRulesCollapsed(collapsed);
    return commitAndShow(true, QString(), QString());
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
        const bool addMoneyExpense = topUpLinks(model_).contains(i);
        if (!model_.replaceExpense(i, expense.amountCents.toDollarsString(), expense.date,
                                   rule.category, expense.tags, expense.name, expense.note,
                                   &error))
            return commitAndShow(false, error, {});
        // As in updateExpense: Dining points means points, any other category means card, and
        // the Add money expense stays card. An amount with a fraction of a cent can't be points,
        // so the model refuses and that expense stays on the card.
        if (!addMoneyExpense) model_.setExpensePayment(i, paymentFor(rule.category, false));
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
    if (summary.assignedCents == 0) return QStringLiteral("Add a budget to start tracking");

    // The month as one budget, so the per-day figure follows the same rounding as a budget's.
    const Budget month{QString(), summary.assignedCents, summary.firstDay, summary.lastDay};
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
std::optional<IncomePlan> parseMonthPlan(const MonthPlanEntry &entry, QString *error) {
    IncomePlan plan;
    // In quarter mode the sheet's amount is the quarter money, read by parseQuarterPlan.
    if (!entry.quarter && !entry.moneyText.trimmed().isEmpty()) {
        const auto money =
            BudgetModel::parseWholeCents(entry.moneyText, QStringLiteral("Monthly money"), error);
        if (!money) return std::nullopt;
        plan.monthlyMoneyCents = *money;
    }
    for (const BillEntry &bill : entry.bills) {
        if (bill.amount.trimmed().isEmpty()) continue;
        const QString name = bill.name.trimmed();
        if (name.isEmpty()) {
            *error = QStringLiteral("Give each bill that has an amount a name.");
            return std::nullopt;
        }
        const auto cents = BudgetModel::parseWholeCents(bill.amount, name, error);
        std::optional<int> dueDay;
        if (!cents || !parseDueDay(bill.dueDay, name, &dueDay, error)) return std::nullopt;
        plan.bills.append({name, *cents, dueDay});
    }
    return plan;
}

// The saved period plan with the sheet's quarter money, and its dates when it sent any.
// The model checks the dates when the plan is set.
std::optional<BudgetPeriodPlan> parseQuarterPlan(const QuarterPlanEntry &entry,
                                                 BudgetPeriodPlan plan, QString *error) {
    plan.quarterMoneyCents.reset();
    if (!entry.moneyText.trimmed().isEmpty()) {
        const auto money =
            BudgetModel::parseWholeCents(entry.moneyText, QStringLiteral("Quarter money"), error);
        if (!money) return std::nullopt;
        plan.quarterMoneyCents = *money;
    }
    if (!entry.customStart.isNull() || !entry.customEnd.isNull()) {
        plan.customStart = entry.customStart;
        plan.customEnd = entry.customEnd;
    }
    return plan;
}

QString quarterTitleOf(const BudgetQuarter &quarter) {
    return quarter.name + kHeadingSeparator +
           QStringLiteral("%1 to %2").arg(monthDay(quarter.start), monthDay(quarter.end));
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

    screen.budgeted = formatMoney(DecimalCents(summary.assignedCents));
    screen.spent = formatMoney(summary.spentCents);
    screen.overBudget = summary.remainingCents.isNegative();
    screen.leftToSpend = formatMoney(screen.overBudget ? DecimalCents() - summary.remainingCents
                                                       : summary.remainingCents);
    screen.leftToSpendLabel =
        screen.overBudget ? QStringLiteral("Over budget") : QStringLiteral("Left to spend");
    screen.leftOf = QStringLiteral("of %1 budgeted").arg(screen.budgeted);
    screen.paceLine = monthPaceLine(summary, today, screen.overBudget);
    screen.spentFraction = spentShare(summary.spentCents, summary.assignedCents);
    screen.status = summary.status;
    const BudgetPeriodPlan &period = model_.periodPlan();
    screen.quarterMode = period.kind == BudgetPeriodKind::Quarter;
    if (summary.leftToBudgetCents && !screen.quarterMode) {
        const DecimalCents &left = *summary.leftToBudgetCents;
        screen.leftToBudget = formatMoney(left);
        screen.leftToBudgetLine = leftToBudgetLine(left, QString());
        screen.leftToBudgetNegative = left.isNegative();
    }

    const std::optional<IncomePlan> &plan = model_.incomePlan();
    const bool hasBills = plan && !plan->bills.isEmpty();
    screen.hasPlan = summary.monthlyMoneyCents || hasBills;
    if (summary.monthlyMoneyCents) screen.monthlyMoney = formatMoney(DecimalCents(*summary.monthlyMoneyCents));
    if (hasBills) screen.fixedBills = formatMoney(DecimalCents(summary.billsCents));

    // The quarter card describes today's quarter whichever month is shown.
    if (screen.quarterMode) {
        const std::optional<BudgetQuarter> quarter = budgetQuarterFor(period, today);
        if (quarter) screen.quarterTitle = quarterTitleOf(*quarter);
        if (quarter && hasBills)
            screen.quarterBills = formatMoney(DecimalCents(
                proratedBillsCents(summary.billsCents, quarter->start, quarter->end)));
        if (period.quarterMoneyCents)
            screen.quarterMoney = formatMoney(DecimalCents(*period.quarterMoneyCents));
        if (const std::optional<QuarterWeek> week = buildQuarterWeek(model_, today)) {
            screen.quarterLeft = formatMoney(week->leftCents);
            screen.quarterLeftNegative = week->leftCents.isNegative();
            screen.weekLeft = formatMoney(week->leftThisWeekCents);
            screen.weekLeftLabel = QStringLiteral("Left to spend this week") + kHeadingSeparator +
                                   QStringLiteral("Week %1 of %2").arg(week->weekNumber).arg(week->weekCount);
            screen.weekLeftNegative = week->leftThisWeekCents.isNegative();
        } else if (!period.quarterMoneyCents) {
            screen.quarterPrompt = QStringLiteral("Add your quarter money");
            screen.quarterPromptHint = kQuarterHelp;
        } else {
            const QVector<BudgetQuarter> calendar = calendarBudgetQuarters();
            screen.quarterPrompt = QStringLiteral("Set your quarter dates");
            screen.quarterPromptHint =
                QStringLiteral("The app knows SCU's quarters from %1 to %2. Choose Set up to pick "
                               "your own start and end dates.")
                    .arg(formatDate(calendar.first().start), formatDate(calendar.last().end));
        }
    }

    for (const BudgetMonthCategory &category : summary.categories)
        screen.categories.append(monthRow(model_.budgets().at(category.budgetIndex), category, today));
    return screen;
}

bool BudgetController::setBudgetPeriod(BudgetPeriodKind kind) {
    BudgetModel next = model_;
    BudgetPeriodPlan plan = model_.periodPlan();
    plan.kind = kind;
    // Only the kind changes, and the kind is never rejected.
    next.setPeriodPlan(plan);
    return keepIfSaved(std::move(next), QStringLiteral("The budget period was not changed: "));
}

BudgetPeriodKind BudgetController::budgetPeriod() const { return model_.periodPlan().kind; }

MonthPlanForm BudgetController::monthPlanForm() const {
    return monthPlanForm(QDate::currentDate());
}

MonthPlanForm BudgetController::monthPlanForm(const QDate &today) const {
    const IncomeForm saved = incomeForm();
    MonthPlanForm form{saved.monthlyMoney, saved.bills};
    const BudgetPeriodPlan &period = model_.periodPlan();
    form.quarter = period.kind == BudgetPeriodKind::Quarter;
    form.quarterHelp = kQuarterHelp;
    if (period.quarterMoneyCents) form.quarterMoney = plainDollars(*period.quarterMoneyCents);
    // Only a calendar quarter spares the student the dates; saved ones just fill the fields.
    if (const std::optional<BudgetQuarter> calendar = budgetQuarterFor(BudgetPeriodPlan(), today))
        form.quarterTitle = quarterTitleOf(*calendar);
    else
        form.needsDates = true;
    form.customStart = period.customStart;
    form.customEnd = period.customEnd;
    return form;
}

bool BudgetController::saveMonthPlan(const MonthPlanEntry &entry) {
    QString error;
    std::optional<IncomePlan> plan = parseMonthPlan(entry, &error);
    if (!plan) return commitAndShow(false, error, {});
    // The change goes onto a copy first, so the decision can compare before and after.
    BudgetModel next = model_;
    if (entry.quarter) {
        if (model_.incomePlan()) plan->monthlyMoneyCents = model_.incomePlan()->monthlyMoneyCents;
        const std::optional<BudgetPeriodPlan> period =
            parseQuarterPlan(*entry.quarter, model_.periodPlan(), &error);
        if (!period || !next.setPeriodPlan(*period, &error)) return commitAndShow(false, error, {});
    }
    if (!next.setIncomePlan(*plan, &error)) return commitAndShow(false, error, {});
    const QString message = entry.quarter ? QStringLiteral("Quarter plan saved.")
                                          : QStringLiteral("Monthly plan saved.");
    // Quarter mode budgets by quarter and hides the monthly Left to budget, so nothing to ask.
    auto decision = entry.quarter ? std::nullopt : decidePlanChange(model_, next, message);
    return saveOrAsk(std::move(next), std::move(decision), message);
}

QuarterPreview BudgetController::previewQuarter(const QString &moneyText,
                                                const QVector<BillEntry> &bills,
                                                const QDate &customStart, const QDate &customEnd,
                                                const QDate &today) const {
    if (moneyText.trimmed().isEmpty()) return {};
    const auto money = BudgetModel::parseWholeCents(moneyText, QString(), nullptr);
    const auto billsCents = billsTotalCents(bills);
    if (!money || !billsCents) return {};

    std::optional<BudgetQuarter> quarter = budgetQuarterFor(BudgetPeriodPlan(), today);
    const bool typedDates = !quarter;
    if (typedDates) {
        BudgetPeriodPlan typed;
        typed.customStart = customStart;
        typed.customEnd = customEnd;
        // The model's own rules decide whether the typed dates can be saved.
        if (!customStart.isValid() || !BudgetModel().setPeriodPlan(typed)) return {};
        quarter = customBudgetQuarter(customStart, customEnd);
        if (customEnd < today)
            return {QStringLiteral("These dates ended %1. Pick dates that include today.")
                        .arg(monthDay(customEnd)),
                    {}, true};
    }
    const qint64 prorated = proratedBillsCents(wholeCentsOf(*billsCents), quarter->start, quarter->end);
    const DecimalCents left = DecimalCents(*money) - DecimalCents(prorated);
    const int weeks = quarterWeekCount(*quarter);

    QuarterPreview preview;
    preview.negative = left.isNegative();
    preview.line = preview.negative
        ? QStringLiteral("%1 more in bills than your quarter money").arg(formatMoney(DecimalCents() - left))
        : QStringLiteral("%1 to spread over %2 %3")
              .arg(formatMoney(left))
              .arg(weeks)
              .arg(weeks == 1 ? QStringLiteral("week") : QStringLiteral("weeks"));
    // Dates that start later still get their share, but the line says when the first week is.
    if (typedDates && !preview.negative && customStart > today)
        preview.line += QStringLiteral(" from %1").arg(monthDay(customStart));
    preview.detail = formatMoney(DecimalCents(*money));
    if (prorated != 0)
        preview.detail += QStringLiteral(" − %1 in bills").arg(formatMoney(DecimalCents(prorated)));
    // Mid-sentence the custom name reads "your dates"; calendar names stay capitalised.
    preview.detail += QStringLiteral(" for ") + (quarter->custom ? quarter->name.toLower() : quarter->name);
    return preview;
}

LeftToBudgetPreview BudgetController::previewLeftToBudget(const QString &moneyText,
                                                          const QVector<BillEntry> &bills,
                                                          int year, int month) const {
    if (moneyText.trimmed().isEmpty()) return {};
    const auto money = BudgetModel::parseWholeCents(moneyText, QString(), nullptr);
    const auto billsCents = billsTotalCents(bills);
    if (!money || !billsCents) return {};

    const BudgetMonthSummary summary = buildBudgetMonth(model_, year, month, QDate(year, month, 1));
    const DecimalCents budgeted(summary.assignedCents);
    const DecimalCents left = DecimalCents(*money) - *billsCents - budgeted;
    const QString minus = QStringLiteral(" \u2212 ");
    QString detail = formatMoney(DecimalCents(*money));
    if (*billsCents != DecimalCents())
        detail += minus + QStringLiteral("%1 in bills").arg(formatMoney(*billsCents));
    detail += minus + QStringLiteral("%1 in %2 budgets")
                          .arg(formatMoney(budgeted),
                               summary.firstDay.toString(QStringLiteral("MMMM")));
    return {leftToBudgetLine(left, QString()), detail, left.isNegative()};
}

DiningScreen BudgetController::diningScreen(const QDate &today) const {
    DiningScreen screen;
    const QVector<DiningQuarter> &quarters = model_.diningQuarters();
    const QVector<DiningEntry> entries = model_.diningLedger();
    const qint64 diningPlusCents = diningPlusBalanceCents(entries, today);
    screen.diningPlus = points(diningPlusCents);
    screen.diningPlusNegative = diningPlusCents < 0;

    // Quarters never overlap, so each entry's unlogged amount comes from at most one of them.
    QVector<qint64> unlogged(entries.size(), 0);
    for (const DiningQuarter &quarter : quarters) {
        const QVector<qint64> inQuarter = diningUnloggedCents(quarter, entries);
        for (qsizetype i = 0; i < entries.size(); ++i) unlogged[i] += inQuarter.at(i);
    }
    const QVector<qsizetype> order = shownDiningOrder();
    const QVector<qsizetype> prepaid = prepaidExpenses(model_);
    const QVector<qsizetype> expenseOrder = shownExpenseOrder();
    const qsizetype entryCount = model_.diningEntries().size();
    for (int row = 0; row < order.size() && row < kDiningRecentCount; ++row) {
        const qsizetype index = order.at(row);
        const DiningEntry &entry = entries.at(index);
        DiningEntryRow shown;
        shown.row = row;
        shown.detail = weekdayDate(entry.date);
        switch (entry.kind) {
        case DiningEntryKind::Purchase:
            shown.title = entry.place.isEmpty() ? QStringLiteral("Purchase") : entry.place;
            shown.amount = QStringLiteral("-") + points(entry.cents);
            shown.expenseRow =
                static_cast<int>(expenseOrder.indexOf(prepaid.at(index - entryCount)));
            break;
        case DiningEntryKind::BalanceUpdate:  // converted on load, so never in the ledger
        case DiningEntryKind::Adjustment: {
            shown.title = QStringLiteral("Balance update");
            const std::optional<qint64> balance = balanceAtEndOf(
                model_, entries, entry.wallet == DiningWallet::DiningPlus, entry.date);
            if (balance) shown.amount = QStringLiteral("= ") + points(*balance);
            break;
        }
        case DiningEntryKind::DiningPlusTopUp:
            shown.title = QStringLiteral("Dining Plus added");
            shown.amount = QStringLiteral("+") + points(entry.cents);
            break;
        }
        if (entry.wallet == DiningWallet::DiningPlus && entry.kind != DiningEntryKind::DiningPlusTopUp)
            shown.detail += kHeadingSeparator + QStringLiteral("Dining Plus");
        if (unlogged.at(index) > 0)
            shown.detail += kHeadingSeparator + QStringLiteral("%1 unlogged").arg(points(unlogged.at(index)));
        screen.recent.append(shown);
    }

    const std::optional<qsizetype> current = currentDiningQuarter(quarters, today);
    if (!current) return screen;
    const DiningQuarter &q = quarters.at(*current);
    const DiningPace pace = diningPace(q, entries, today);
    const bool started = today >= q.start;
    const bool ended = today > q.end;

    screen.hasQuarter = true;
    screen.start = q.start;
    screen.end = q.end;
    screen.title = q.name + kHeadingSeparator + q.plan;
    screen.pointsHeading = QStringLiteral("Points left") + kHeadingSeparator + weekdayDate(today);
    screen.pointsLeft = points(pace.balanceCents);
    screen.negative = pace.balanceCents < 0;
    screen.status = budgetStatusOf(pace.status);
    screen.statusText = statusText(screen.status);
    if (!started)
        screen.safePace = QStringLiteral("%1 starts %2.").arg(q.name, weekdayDate(q.start));
    else if (ended)
        screen.safePace = QStringLiteral("%1 ended %2.").arg(q.name, monthDay(q.end));
    else if (today.daysTo(q.end) + 1 < kDaysPerWeek)
        screen.safePace = QStringLiteral("That's %1 a day until finals end %2.")
                              .arg(points(pace.safePerDayCents), monthDay(q.end));
    else
        screen.safePace = QStringLiteral("That's %1 a day, or %2 a week, until finals end %3.")
                              .arg(points(pace.safePerDayCents),
                                   points(pace.safePerDayCents * kDaysPerWeek), monthDay(q.end));
    if (q.setAsideCents > 0)
        screen.setAside = QStringLiteral("%1 kept for later").arg(points(q.setAsideCents));
    // After the end there is no pace to show: the page keeps the points left, the heads-up and the next quarter.
    if (!ended) {
        if (started) {
            screen.yourPace = pace.yourPerDayCents
                                  ? QStringLiteral("You're using %1 a day").arg(points(*pace.yourPerDayCents))
                                  : QStringLiteral("Your pace shows after %1 days.").arg(kDiningPaceWarmupDays);
        }
        if (pace.runsOutOn)
            screen.projection = QStringLiteral("At this pace you'll run out around %1")
                                    .arg(weekdayDate(*pace.runsOutOn));
        else if (pace.projectedEndCents)
            screen.projection = QStringLiteral("At this pace you'll end with %1")
                                    .arg(pointCount(wholePoints(*pace.projectedEndCents)));
    }

    const qint64 lost = wholePoints(pace.pointsLostCents);
    if (lost >= 1 && today >= q.end.addDays(1 - kDiningHeadsUpDays)) {
        // The term the points roll into comes from the dining rule; empty means every point is lost.
        const std::optional<QString> into = diningCarryOverInto(q);
        screen.headsUp =
            into
                ? QStringLiteral("About %1 won't carry over. Up to %2 roll into %3; the rest are lost.")
                      .arg(pointCount(lost))
                      .arg(kDiningCarryCapCents / 100)
                      .arg(*into)
                : QStringLiteral("All points left after %1 are lost. At this pace that's %2, about $%3.")
                      .arg(monthDay(q.end), pointCount(lost),
                           QLocale(QLocale::English, QLocale::UnitedStates).toString(lost));
    }

    DiningChart &chart = screen.chart;
    chart.dayCount = pace.quarterDays;
    qint64 peakCents = pace.openingCents;
    for (qint64 cents : pace.dailyBalanceCents) {
        chart.values.append(static_cast<double>(cents) / 100.0);
        peakCents = std::max(peakCents, cents);
    }
    chart.referenceStart = static_cast<double>(pace.openingCents) / 100.0;
    chart.top = static_cast<double>(peakCents) / 100.0;
    const QLocale us(QLocale::English, QLocale::UnitedStates);
    chart.topTick = us.toString(wholePoints(peakCents));
    chart.middleTick = us.toString(qRound64(static_cast<double>(peakCents) / 200.0));
    chart.firstLabel = monthDay(q.start);
    chart.lastLabel = monthDay(q.end);


    if (ended) {
        // A Law plan's next term is the next law semester, not the next quarter.
        const std::optional<DiningQuarterPreset> preset = q.plan == QStringLiteral("Law")
                                                              ? diningLawSemesterPresetFor(today)
                                                              : diningQuarterPresetFor(today);
        screen.nextQuarter = preset ? QStringLiteral("Set up %1").arg(preset->name)
                                    : QStringLiteral("Set up next quarter");
    }
    return screen;
}

DiningSetupForm BudgetController::diningSetupForm(const QDate &today, bool editCurrent) const {
    DiningSetupForm form;
    for (const DiningPlanPreset &preset : diningPlanPresets()) {
        // Law follows the law school's semesters; every other plan follows the quarters.
        const std::optional<DiningQuarterPreset> term = preset.plan == QStringLiteral("Law")
                                                            ? diningLawSemesterPresetFor(today)
                                                            : diningQuarterPresetFor(today);
        DiningPlanOption option;
        option.plan = preset.plan;
        option.points = plainDollars(preset.pointsCents);
        if (term) {
            option.name = term->name;
            option.start = term->start;
            option.end = term->end;
        }
        form.plans.append(option);
    }
    form.plans.append({QStringLiteral("Custom"), QString(), {}, {}, {}});

    const QVector<DiningQuarter> &quarters = model_.diningQuarters();
    const std::optional<qsizetype> current = currentDiningQuarter(quarters, today);
    if (editCurrent && current) {
        const DiningQuarter &q = quarters.at(*current);
        form.editing = static_cast<int>(*current);
        form.plan = q.plan;
        form.name = q.name;
        form.points = plainDollars(q.startingCents);
        form.carried = plainDollars(q.carriedCents);
        form.setAside = plainDollars(q.setAsideCents);
        form.start = q.start;
        form.end = q.end;
        return form;
    }

    form.plan = diningPlanPresets().first().plan;
    form.points = form.plans.first().points;
    const std::optional<DiningQuarterPreset> preset = diningQuarterPresetFor(today);
    if (!preset) return form;
    form.name = preset->name;
    form.start = preset->start;
    form.end = preset->end;
    // The carry comes from the quarter that ended last before this one starts.
    const DiningQuarter *previous = nullptr;
    for (const DiningQuarter &q : quarters)
        if (q.end < form.start && (!previous || q.end > previous->end)) previous = &q;
    if (previous) {
        if (const auto carried = diningCarryOverCents(*previous, model_.diningLedger(), form.start))
            form.carried = plainDollars(*carried);
    }
    return form;
}

bool BudgetController::saveDiningQuarter(const DiningQuarterEntry &entry) {
    QString error;
    const QString label = QStringLiteral("Points");
    // Carried and set-aside points are optional; empty means none.
    const auto optionalPoints = [&](const QString &text) -> std::optional<qint64> {
        if (text.trimmed().isEmpty()) return 0;
        return BudgetModel::parseWholeCents(text, label, &error);
    };
    const std::optional<qint64> starting = BudgetModel::parseWholeCents(entry.pointsText, label, &error);
    if (!starting) return commitAndShow(false, error, QString());
    const std::optional<qint64> carried = optionalPoints(entry.carriedText);
    if (!carried) return commitAndShow(false, error, QString());
    const std::optional<qint64> setAside = optionalPoints(entry.setAsideText);
    if (!setAside) return commitAndShow(false, error, QString());

    DiningQuarter q;
    q.name = entry.name;
    q.plan = entry.plan;
    q.start = entry.start;
    q.end = entry.end;
    q.startingCents = *starting;
    q.carriedCents = *carried;
    q.setAsideCents = *setAside;
    const bool saved = entry.editing >= 0 ? model_.updateDiningQuarter(entry.editing, q, &error)
                                          : model_.addDiningQuarter(q, &error);
    return commitAndShow(saved, error, QStringLiteral("Quarter saved."));
}

bool BudgetController::updateDiningBalance(const QString &pointsText, const QDate &date,
                                           bool diningPlus) {
    QString error;
    const std::optional<DiningEntry> adjustment =
        balanceAdjustment(model_, model_.diningLedger(), pointsText, date, diningPlus, &error);
    if (!adjustment || !model_.addDiningEntry(*adjustment, &error))
        return commitAndShow(false, error, QString());
    return commitAndShow(true, QString(), QStringLiteral("Balance updated."));
}

bool BudgetController::addDiningPlus(const QString &amountText, const QDate &date) {
    QString error;
    const std::optional<qint64> cents =
        BudgetModel::parseWholeCents(amountText, QStringLiteral("Amount"), &error);
    if (!cents) return commitAndShow(false, error, QString());
    DiningEntry entry;
    entry.wallet = DiningWallet::DiningPlus;
    entry.kind = DiningEntryKind::DiningPlusTopUp;
    entry.date = date;
    entry.cents = *cents;
    BudgetModel next = model_;
    if (!next.addDiningEntry(entry, &error) ||
        !next.addExpense(plainDollars(*cents), date, kDiningPointsCategory, {}, kDiningPlusExpenseName,
                         QString(), &error))
        return commitAndShow(false, error, QString());
    const qsizetype expenseIndex = next.expenses().size() - 1;
    return saveExpenseChange(std::move(next), expenseIndex, QStringLiteral("Dining Plus added."));
}

std::optional<DiningEntryForm> BudgetController::diningEntryForm(int row) const {
    const QVector<qsizetype> order = shownDiningOrder();
    if (row < 0 || row >= order.size() || order.at(row) >= model_.diningEntries().size())
        return std::nullopt;
    const DiningEntry &entry = model_.diningEntries().at(order.at(row));
    const bool diningPlus = entry.wallet == DiningWallet::DiningPlus;
    if (entry.kind != DiningEntryKind::Adjustment)
        return DiningEntryForm{row, static_cast<DiningEntryType>(entry.kind), diningPlus,
                               plainDollars(entry.cents), entry.date, entry.place};
    // An adjustment is edited as the balance it gives at the end of its date.
    const std::optional<qint64> balance =
        balanceAtEndOf(model_, model_.diningLedger(), diningPlus, entry.date);
    return DiningEntryForm{row, DiningEntryType::BalanceUpdate, diningPlus,
                           balance ? plainDollars(*balance) : QString(), entry.date, QString()};
}

bool BudgetController::updateDiningEntry(int row, const QString &amountText, const QDate &date,
                                         const QString &place, bool diningPlus) {
    const QVector<qsizetype> order = shownDiningOrder();
    if (row < 0 || row >= order.size())
        return commitAndShow(false, QStringLiteral("Choose a dining entry."), QString());
    const qsizetype index = order.at(row);
    if (index >= model_.diningEntries().size())
        return commitAndShow(false, kEditFromExpense, QString());
    const DiningEntryKind kind = model_.diningEntries().at(index).kind;
    QString error;
    std::optional<DiningEntry> entry;
    if (kind == DiningEntryKind::Adjustment) {
        // The new change is measured without the old adjustment.
        QVector<DiningEntry> others = model_.diningLedger();
        others.remove(index);
        entry = balanceAdjustment(model_, others, amountText, date, diningPlus, &error);
    } else if (const std::optional<qint64> cents =
                   BudgetModel::parseWholeCents(amountText, QStringLiteral("Amount"), &error)) {
        entry = DiningEntry{diningPlus ? DiningWallet::DiningPlus : DiningWallet::Resident, kind,
                            date, *cents, place};
    }
    if (!entry) return commitAndShow(false, error, QString());
    BudgetModel next = model_;
    if (!next.replaceDiningEntry(index, *entry, &error))
        return commitAndShow(false, error, QString());
    const QString message = QStringLiteral("Entry updated.");
    // A top-up's expense moves with it, through the expense path so a budget it takes over asks.
    const qsizetype linked = topUpLinks(model_).at(index);
    if (linked < 0) return saveOrAsk(std::move(next), std::nullopt, message);
    const Expense &expense = model_.expenses().at(linked);
    if (!next.replaceExpense(linked, plainDollars(entry->cents), date, expense.category, expense.tags,
                             expense.name, expense.note, &error))
        return commitAndShow(false, error, QString());
    return saveExpenseChange(std::move(next), linked, message);
}

bool BudgetController::setDiningCardHidden(bool hidden) {
    model_.setDiningCardHidden(hidden);
    return commitAndShow(true, QString(), QString());
}

bool BudgetController::diningCardHidden() const { return model_.diningCardHidden(); }

int BudgetController::postDueSubscriptions(const QDate &today) {
    // The waiting question holds a copy of the model; posting now would make its answer stale.
    if (pendingDecision_) return 0;
    BudgetModel next = model_;
    int added = 0;
    QString error;
    for (qsizetype i = 0; i < next.subscriptions().size(); ++i) {
        const std::optional<int> charged = chargeDue(next, i, today, &error);
        if (!charged) {
            if (display_) display_->showMessage(error, true);
            return 0;
        }
        added += *charged;
    }
    if (added == 0) return 0;
    // Saved before it is kept, so charges that could not be saved are posted again next time
    // instead of living only in memory.
    if (store_ && !store_->save(next, &error)) {
        if (display_)
            display_->showMessage(QStringLiteral("Subscription charges were not added: ") + error, true);
        return 0;
    }
    model_ = std::move(next);
    if (display_) {
        const Expense &last = model_.expenses().back();
        display_->showScreen(screen());
        display_->showMessage(added == 1 ? QStringLiteral("Added your %1 charge for %2.")
                                               .arg(last.name, weekdayDate(last.date))
                                         : QStringLiteral("Added %1 subscription charges.").arg(added),
                              false);
    }
    return added;
}

bool BudgetController::addRepeatingExpense(const QString &amountText, const QDate &date,
                                           const QString &category, const QStringList &tags,
                                           const QString &name, const QDate &today) {
    if (name.trimmed().isEmpty())
        return commitAndShow(false, QStringLiteral("Name the expense to repeat it every month."), {});
    if (paymentFor(category, false) != ExpensePayment::Card)
        return commitAndShow(false, QStringLiteral("Dining points expenses can't repeat."), {});
    QString error;
    const std::optional<qint64> cents =
        BudgetModel::parseWholeCents(amountText, QStringLiteral("Amount"), &error);
    if (!cents) return commitAndShow(false, error, {});
    BudgetModel next = model_;
    if (!next.addExpense(amountText, date, category, tags, name, QString(), &error))
        return commitAndShow(false, error, {});
    const qsizetype expenseIndex = next.expenses().size() - 1;
    // The expense is this month's charge, so the subscription starts as charged for its month.
    Subscription s;
    s.name = name;
    s.amountCents = *cents;
    s.category = category;
    s.billingDay = date.day();
    s.lastChargedMonth = QDate(date.year(), date.month(), 1);
    if (!next.addSubscription(s, &error) ||
        !chargeDue(next, next.subscriptions().size() - 1, today, &error))
        return commitAndShow(false, error, {});
    const QString message = QStringLiteral("Expense saved. %1 now repeats every month.")
                                .arg(next.subscriptions().constLast().name);
    return saveExpenseChange(std::move(next), expenseIndex, message);
}

QVector<qsizetype> BudgetController::shownSubscriptionOrder() const {
    const QVector<Subscription> &subscriptions = model_.subscriptions();
    QVector<qsizetype> order(subscriptions.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&subscriptions](qsizetype a, qsizetype b) {
        const QDate nextA = nextSubscriptionCharge(subscriptions.at(a));
        const QDate nextB = nextSubscriptionCharge(subscriptions.at(b));
        if (nextA != nextB) return nextA < nextB;
        return subscriptions.at(a).name.compare(subscriptions.at(b).name, Qt::CaseInsensitive) < 0;
    });
    return order;
}

SubscriptionsScreen BudgetController::subscriptionsScreen(const QDate &today) const {
    SubscriptionsScreen screen;
    for (qsizetype index : shownSubscriptionOrder()) {
        const Subscription &s = model_.subscriptions().at(index);
        // A charge still waiting to be posted is due now, so it shows as today.
        const QDate next = std::max(nextSubscriptionCharge(s), today);
        const qint64 days = today.daysTo(next);
        SubscriptionRow row;
        row.name = s.name;
        row.amount = formatMoney(DecimalCents(s.amountCents));
        row.category = s.category.isEmpty() ? QStringLiteral("Uncategorized") : s.category;
        row.nextCharge = days == 0   ? QStringLiteral("Next charge today")
                         : days == 1 ? QStringLiteral("Next charge tomorrow")
                                     : QStringLiteral("Next charge ") + weekdayDate(next);
        screen.rows.append(row);
    }
    if (screen.rows.isEmpty()) return screen;
    const DecimalCents monthly(model_.subscriptionsMonthlyCents());
    // Added up in DecimalCents, which does not overflow where twelve qint64 months could.
    DecimalCents yearly;
    for (int month = 0; month < 12; ++month) yearly = yearly + monthly;
    screen.monthlyTotal = formatMoney(monthly) + QStringLiteral(" a month");
    screen.yearlyTotal = formatMoney(yearly) + QStringLiteral(" a year");
    return screen;
}

std::optional<SubscriptionForm> BudgetController::subscriptionForm(int row) const {
    const QVector<qsizetype> order = shownSubscriptionOrder();
    if (row < 0 || row >= order.size()) return std::nullopt;
    const Subscription &s = model_.subscriptions().at(order.at(row));
    return SubscriptionForm{s.name, plainDollars(s.amountCents), s.category,
                            QString::number(s.billingDay)};
}

bool BudgetController::saveSubscription(const SubscriptionEntry &entry, const QDate &today) {
    QString error;
    const std::optional<qint64> cents =
        BudgetModel::parseWholeCents(entry.amountText, QStringLiteral("Amount"), &error);
    if (!cents) return commitAndShow(false, error, {});
    Subscription s;
    s.name = entry.name;
    s.amountCents = *cents;
    s.category = entry.category;
    // Text that is not a number reads as 0, which the Model refuses as a day.
    s.billingDay = entry.billingDayText.trimmed().toInt();
    BudgetModel next = model_;
    if (entry.editing >= 0) {
        const QVector<qsizetype> order = shownSubscriptionOrder();
        const qsizetype index = entry.editing < order.size() ? order.at(entry.editing) : -1;
        if (index >= 0) s.lastChargedMonth = model_.subscriptions().at(index).lastChargedMonth;
        const bool replaced = next.replaceSubscription(index, s, &error);
        // A new day can make a charge due now; it posts in this save, never through a decision.
        if (replaced && !chargeDue(next, index, today, &error)) return commitAndShow(false, error, {});
        if (replaced) model_ = std::move(next);
        return commitAndShow(replaced, error,
                             replaced ? QStringLiteral("%1 updated.").arg(model_.subscriptions().at(index).name)
                                      : QString());
    }
    s.lastChargedMonth = subscriptionStartMonth(s.billingDay, today);
    if (!next.addSubscription(s, &error)) return commitAndShow(false, error, {});
    const std::optional<int> charged = chargeDue(next, next.subscriptions().size() - 1, today, &error);
    if (!charged) return commitAndShow(false, error, {});
    model_ = std::move(next);
    const QString name = model_.subscriptions().constLast().name;
    return commitAndShow(true, {},
                         *charged > 0 ? QStringLiteral("%1 added. Today's %2 charge is in Expenses.")
                                            .arg(name, formatMoney(DecimalCents(*cents)))
                                      : QStringLiteral("%1 added.").arg(name));
}

bool BudgetController::removeSubscriptionAndShow(qsizetype index) {
    const QVector<Subscription> &subscriptions = model_.subscriptions();
    const QString name = index >= 0 && index < subscriptions.size() ? subscriptions.at(index).name
                                                                    : QString();
    QString error;
    const bool removed = model_.removeSubscription(index, &error);
    return commitAndShow(removed, error, kSubscriptionCancelled.arg(name));
}

bool BudgetController::cancelSubscription(int row) {
    const QVector<qsizetype> order = shownSubscriptionOrder();
    return removeSubscriptionAndShow(row >= 0 && row < order.size() ? order.at(row) : -1);
}

bool BudgetController::cancelSubscriptionForExpense(int shownExpenseRow) {
    const QVector<qsizetype> order = shownExpenseOrder();
    const qsizetype index =
        shownExpenseRow >= 0 && shownExpenseRow < order.size()
            ? subscriptionChargedBy(model_, model_.expenses().at(order.at(shownExpenseRow)))
            : -1;
    return removeSubscriptionAndShow(index);
}

namespace {
// Reads the picked file within the size limit; an empty or unreadable file sets error.
CsvImport::Table readCsvFile(const QString &path) {
    CsvImport::Table table;
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
        table.error = QStringLiteral("This file couldn't be opened.");
        return table;
    }
    const QByteArray bytes = file.read(CsvImport::maxFileBytes + 1);
    if (file.error() != QFileDevice::NoError) {
        table.error = QStringLiteral("This file couldn't be read: ") + file.errorString();
        return table;
    }
    if (bytes.size() > CsvImport::maxFileBytes) {
        table.error = QStringLiteral("This file is over 2 MB. Export a shorter date range.");
        return table;
    }
    table = CsvImport::readTable(bytes);
    if (table.error.isEmpty() && table.records.isEmpty())
        table.error = QStringLiteral("This file is empty.");
    return table;
}

// Empty when the records after the header are within the limit and there is at least one.
QString rowCountError(const CsvImport::Table &table, int headerRecord) {
    const qsizetype dataRows = table.records.size() - (headerRecord + 1);
    if (dataRows > CsvImport::maxDataRows) return QString::fromLatin1(CsvImport::tooManyRowsMessage);
    if (dataRows <= 0) return QStringLiteral("This file has no rows to read.");
    return QString();
}

QString plainAmount(const DecimalCents &amount) {
    return formatMoney(amount).remove(QLatin1Char('$')).remove(QLatin1Char(','));
}

// Expenses already in the budget or earlier in the file. A row from the app's own export
// (it carries the file's category) matches by date, amount and category; any other by date,
// amount and name, a blank name included.
class SeenExpenses {
public:
    explicit SeenExpenses(const QVector<Expense> &expenses) {
        for (const Expense &e : expenses) add(e.date, e.amountCents, e.name, e.category);
    }
    bool contains(const QDate &date, const DecimalCents &amount, const QString &name,
                  const std::optional<QString> &fileCategory) const {
        const QString prefix = keyPrefix(date, amount);
        return fileCategory ? byCategory_.contains(prefix + *fileCategory)
                            : byName_.contains(prefix + normalizedRuleText(name));
    }
    void add(const QDate &date, const DecimalCents &amount, const QString &name,
             const QString &category) {
        const QString prefix = keyPrefix(date, amount);
        byName_.insert(prefix + normalizedRuleText(name));
        byCategory_.insert(prefix + category);
    }

private:
    static QString keyPrefix(const QDate &date, const DecimalCents &amount) {
        return date.toString(Qt::ISODate) + QLatin1Char('|') + amount.toString() + QLatin1Char('|');
    }
    QSet<QString> byName_;
    QSet<QString> byCategory_;
};

// Counts every row and lists the new spending, with the category the rules suggest.
void addRows(ImportPreview &preview, const BudgetModel &model, const CsvImport::Table &table,
             const CsvImport::Layout &layout) {
    preview.formatName = layout.formatName;
    preview.categories = ruleCategories();
    SeenExpenses seen(model.expenses());
    for (const CsvImport::Row &row : CsvImport::readRows(table, layout)) {
        ++preview.rowsFound;
        if (row.kind == CsvImport::RowKind::Bad) {
            ++preview.badRows;
            if (preview.badNotes.size() < 5)
                preview.badNotes << QStringLiteral("Line %1: %2").arg(row.line).arg(row.reason);
            continue;
        }
        if (row.kind == CsvImport::RowKind::NotSpending) {
            ++preview.notSpending;
            continue;
        }
        // The app's own export says "Uncategorized" for an empty category.
        std::optional<QString> fileCategory;
        if (layout.category >= 0)
            fileCategory = row.category.compare(QStringLiteral("Uncategorized"), Qt::CaseInsensitive) == 0
                               ? QString()
                               : row.category;
        // The pill needs a category its menu lists, so any other category shows as Other.
        const QString category =
            ruleCategories().contains(row.category)
                ? row.category
                : suggestedCategory(row.name, model.rules(), model.disabledBuiltInRules())
                      .value_or(QStringLiteral("Other"));
        if (seen.contains(row.date, row.amount, row.name, fileCategory)) {
            ++preview.duplicates;
            continue;
        }
        seen.add(row.date, row.amount, row.name, fileCategory.value_or(category));
        preview.rows.append({row.line, row.date, formatDate(row.date), row.name,
                             formatMoney(row.amount), plainAmount(row.amount), category,
                             fileCategory});
    }
}

// The Match the columns step: the header titles, two samples per column, and a guess with
// spending pre-set to the file's majority sign.
void askForColumns(ImportPreview &preview, const CsvImport::Table &table,
                   const CsvImport::Layout &layout) {
    preview.needsColumns = true;
    const QStringList &header = table.records.at(layout.headerRecord);
    for (const QString &title : header) preview.columnTitles << title.trimmed();
    preview.samples.resize(header.size());
    int negatives = 0, positives = 0;
    for (qsizetype r = layout.headerRecord + 1; r < table.records.size(); ++r) {
        const QStringList &record = table.records.at(r);
        for (qsizetype c = 0; c < header.size(); ++c)
            if (preview.samples[c].size() < 2) preview.samples[c] << record.value(c).trimmed();
        const std::optional<DecimalCents> amount = CsvImport::parseAmount(record.value(layout.amount));
        if (amount) ++(amount->isNegative() ? negatives : positives);
    }
    preview.columns.hasHeader = true;
    preview.columns.date = layout.date;
    preview.columns.name = layout.name;
    preview.columns.amount = layout.amount;
    preview.columns.debit = layout.debit;
    preview.columns.credit = layout.credit;
    preview.columns.spendingNegative = negatives >= positives;
}

QString importMessage(const ImportResult &result) {
    QString text = result.added == 0   ? QStringLiteral("No new expenses to add.")
                   : result.added == 1 ? QStringLiteral("Added 1 expense (%1).").arg(result.total)
                                       : QStringLiteral("Added %1 expenses (%2).")
                                             .arg(result.added)
                                             .arg(result.total);
    QStringList skipped;
    if (result.duplicates > 0)
        skipped << QStringLiteral("%1 already in Expenses").arg(result.duplicates);
    if (result.notSpending > 0)
        skipped << (result.notSpending == 1
                        ? QStringLiteral("1 payment or income")
                        : QStringLiteral("%1 payments or income").arg(result.notSpending));
    if (result.badRows > 0)
        skipped << (result.badRows == 1 ? QStringLiteral("1 unreadable row")
                                        : QStringLiteral("%1 unreadable rows").arg(result.badRows));
    if (!skipped.isEmpty())
        text += QStringLiteral(" Skipped ") + skipped.join(QStringLiteral(", ")) + QLatin1Char('.');
    return text;
}
}  // namespace

ImportPreview BudgetController::previewCsvImport(const QString &path) const {
    ImportPreview preview;
    preview.path = path;
    preview.fileName = QFileInfo(path).fileName();
    const CsvImport::Table table = readCsvFile(path);
    const CsvImport::Layout layout =
        table.error.isEmpty() ? CsvImport::detectLayout(table) : CsvImport::Layout();
    preview.error = table.error.isEmpty() ? rowCountError(table, layout.headerRecord) : table.error;
    if (!preview.error.isEmpty()) return preview;
    // An unknown header, or a bare signed Amount whose sign banks disagree on, is matched by hand.
    if (layout.formatName.isEmpty())
        askForColumns(preview, table, layout);
    else
        addRows(preview, model_, table, layout);
    return preview;
}

ImportPreview BudgetController::previewCsvImport(const QString &path,
                                                 const CsvColumns &columns) const {
    ImportPreview preview;
    preview.path = path;
    preview.fileName = QFileInfo(path).fileName();
    CsvImport::Layout layout;
    layout.headerRecord = columns.hasHeader ? 0 : -1;
    layout.date = columns.date;
    layout.name = columns.name;
    layout.amount = columns.amount;
    layout.debit = columns.debit;
    layout.credit = columns.credit;
    // readRows reads a filled Debit as a positive amount, so the sign choice is only for Amount.
    const bool split = columns.debit >= 0 && (columns.credit >= 0 || columns.amount < 0);
    layout.sign = split || !columns.spendingNegative ? CsvImport::Sign::SpendingPositive
                                                     : CsvImport::Sign::SpendingNegative;
    const CsvImport::Table table = readCsvFile(path);
    preview.error = table.error.isEmpty() ? rowCountError(table, layout.headerRecord) : table.error;
    if (preview.error.isEmpty()) addRows(preview, model_, table, layout);
    return preview;
}

ImportResult BudgetController::importCsvRows(const ImportPreview &preview, const QDate &today) {
    ImportResult result;
    result.duplicates = preview.duplicates;
    result.notSpending = preview.notSpending;
    result.badRows = preview.badRows;
    result.tag = preview.tagPrefix + monthDay(today);
    const QString note =
        QStringLiteral("Imported from %1 on %2.").arg(preview.fileName.left(80), formatDate(today));

    // Checked again against the model as it is now: it may have changed since the preview.
    BudgetModel next = model_;
    SeenExpenses seen(next.expenses());
    QVector<ImportedExpense> batch;
    DecimalCents total;
    QString error;
    for (const ImportPreviewRow &row : preview.rows) {
        const std::optional<DecimalCents> amount = DecimalCents::fromDollars(row.amountText);
        // The category the file gave, unless the student picked another in the sheet.
        const QString category = row.fileCategory ? *row.fileCategory : row.category;
        if (amount && seen.contains(row.date, *amount, row.name, row.fileCategory)) {
            ++result.duplicates;
            continue;
        }
        if (!next.addExpense(row.amountText, row.date, category, {result.tag}, row.name, note,
                             &error)) {
            commitAndShow(false, QStringLiteral("Nothing was imported. Line %1: %2").arg(row.line).arg(error),
                          QString());
            return ImportResult();
        }
        const Expense &added = next.expenses().back();
        seen.add(added.date, added.amountCents, added.name, added.category);
        total = total + added.amountCents;
        batch.append({added.date, added.amountCents.toString(), added.name, added.category, added.tags});
    }

    result.added = static_cast<int>(batch.size());
    result.total = formatMoney(total);
    result.message = importMessage(result);
    if (result.added == 0) {
        // Nothing to save, and the earlier import stays undoable.
        endPendingQuestions();
        if (display_) display_->showMessage(result.message, false);
        return result;
    }
    if (!keepIfSaved(std::move(next), QStringLiteral("Your expenses were not imported: ")))
        return ImportResult();
    // Undo is offered until the next import.
    lastImport_ = batch;
    lastImportTag_ = result.tag;
    result.canUndo = true;
    if (display_) display_->showMessage(result.message, false);
    return result;
}

bool BudgetController::undoLastImport() {
    if (lastImport_.isEmpty()) return false;
    BudgetModel next = model_;
    for (const ImportedExpense &copy : lastImport_) {
        qsizetype index = next.expenses().size() - 1;
        while (index >= 0) {
            const Expense &e = next.expenses().at(index);
            if (e.date == copy.date && e.amountCents.toString() == copy.amountCents &&
                e.name == copy.name && e.category == copy.category && e.tags == copy.tags)
                break;
            --index;
        }
        if (index < 0) {
            return commitAndShow(false,
                                 QStringLiteral("Some imported expenses changed, so the import "
                                                "can't be undone. Filter by the tag %1 to find them.")
                                     .arg(lastImportTag_),
                                 QString());
        }
        next.removeExpense(index);
    }
    if (!keepIfSaved(std::move(next), QStringLiteral("The import was not undone: "))) return false;
    const qsizetype removed = lastImport_.size();
    lastImport_.clear();
    lastImportTag_.clear();
    if (display_)
        display_->showMessage(removed == 1
                                  ? QStringLiteral("Import undone: removed 1 expense.")
                                  : QStringLiteral("Import undone: removed %1 expenses.").arg(removed),
                              false);
    return true;
}

bool BudgetController::keepIfSaved(BudgetModel next, const QString &failure) {
    endPendingQuestions();
    QString error;
    if (store_ && !store_->save(next, &error)) {
        if (display_) display_->showMessage(failure + error, true);
        return false;
    }
    model_ = std::move(next);
    if (display_) display_->showScreen(screen());
    return true;
}

ImportPreview BudgetController::previewBankImport(const QJsonArray &transactions) const {
    ImportPreview preview;
    preview.fileName = QStringLiteral("your bank");
    preview.formatName = QString::fromLatin1(PlaidImport::formatName);
    preview.tagPrefix = QStringLiteral("Bank ");
    const CsvImport::Table table = PlaidImport::tableFromTransactions(transactions);
    const CsvImport::Layout layout = PlaidImport::layout();
    // No posted transactions is nothing new from the bank, not an empty file, so only the
    // row limit applies.
    if (!table.records.isEmpty()) preview.error = rowCountError(table, layout.headerRecord);
    if (preview.error.isEmpty()) addRows(preview, model_, table, layout);
    return preview;
}

namespace {
// What the spending plan covers: the quarter holding today in Quarter mode (the dates the
// Budgets tab's quarter card uses), else today's calendar month.
struct PlanPeriod {
    BudgetPeriodKind kind;
    QString label;
    QDate start, end;
};

PlanPeriod planPeriodFor(const BudgetModel &model, const QDate &today) {
    const BudgetPeriodPlan &plan = model.periodPlan();
    if (plan.kind == BudgetPeriodKind::Quarter) {
        if (const std::optional<BudgetQuarter> quarter = budgetQuarterFor(plan, today))
            return {BudgetPeriodKind::Quarter, quarterTitleOf(*quarter), quarter->start, quarter->end};
    }
    const QDate first(today.year(), today.month(), 1);
    return {BudgetPeriodKind::Monthly, first.toString(QStringLiteral("MMMM yyyy")), first,
            first.addMonths(1).addDays(-1)};
}

// The category's budget that runs exactly start..end, or -1.
qsizetype exactBudgetIndex(const BudgetModel &model, const QString &category, const QDate &start,
                           const QDate &end) {
    const QVector<Budget> &budgets = model.budgets();
    for (qsizetype i = 0; i < budgets.size(); ++i) {
        const Budget &budget = budgets.at(i);
        if (budget.category == category && budget.startDate == start && budget.endDate == end) return i;
    }
    return -1;
}

// Whole cents spent in the category from start to end, both counted, as a budget counts them.
qint64 categorySpentCents(const BudgetModel &model, const QString &category, const QDate &start,
                          const QDate &end) {
    const Budget range{category, 0, start, end};
    DecimalCents total;
    for (const Expense &expense : model.expenses())
        if (matchesBudget(expense, range)) total = total + expense.amountCents;
    return wholeCentsOf(total);
}
}  // namespace

AdvisorInput BudgetController::spendingPlanInput(const QDate &today) const {
    const PlanPeriod period = planPeriodFor(model_, today);
    AdvisorInput input;
    input.period = period.kind;
    input.periodLabel = period.label;
    input.daysLeft = int(today.daysTo(period.end)) + 1;
    const std::optional<IncomePlan> &plan = model_.incomePlan();
    const qint64 monthlyBills = plan ? plan->billsCents() : 0;
    if (period.kind == BudgetPeriodKind::Quarter) {
        if (model_.periodPlan().quarterMoneyCents) input.moneyCents = *model_.periodPlan().quarterMoneyCents;
        input.billsCents = proratedBillsCents(monthlyBills, period.start, period.end);
    } else {
        if (plan && plan->monthlyMoneyCents) input.moneyCents = *plan->monthlyMoneyCents;
        input.billsCents = monthlyBills;
    }
    input.subscriptionsCents = model_.subscriptionsMonthlyCents();

    // The three full calendar months before today's month.
    const QDate thisMonth(today.year(), today.month(), 1);
    const QDate averageStart = thisMonth.addMonths(-3);
    const QDate averageEnd = thisMonth.addDays(-1);
    for (const QString &name : ruleCategories()) {
        AdvisorCategory category;
        category.name = name;
        const qsizetype budget = exactBudgetIndex(model_, name, period.start, period.end);
        if (budget >= 0) category.budgetCents = model_.budgets().at(budget).amountCents;
        category.spentCents = categorySpentCents(model_, name, period.start, period.end);
        category.averageCents = categorySpentCents(model_, name, averageStart, averageEnd) / 3;
        input.categories.append(category);
    }

    for (const DiningQuarter &quarter : model_.diningQuarters()) {
        if (today < quarter.start || today > quarter.end) continue;
        const DiningPace pace = diningPace(quarter, model_.diningEntries(), today);
        input.hasDining = true;
        input.diningPointsLeft = double(pace.balanceCents) / 100.0;
        input.diningPacePointsLeft = double(pace.scuLineCents) / 100.0;
        break;
    }
    return input;
}

int BudgetController::applySpendingPlan(const SpendingPlan &plan, const QDate &today) {
    const PlanPeriod period = planPeriodFor(model_, today);
    // Lower budgets first so a plan that fits overall never trips the over-money question midway.
    QVector<PlanRecommendation> ordered = plan.recommendations;
    std::stable_partition(ordered.begin(), ordered.end(), [&](const PlanRecommendation &recommendation) {
        const qsizetype index =
            exactBudgetIndex(model_, recommendation.category, period.start, period.end);
        return index >= 0 && recommendation.amountCents < model_.budgets().at(index).amountCents;
    });
    int set = 0;
    for (const PlanRecommendation &recommendation : ordered) {
        const QString amount = plainDollars(recommendation.amountCents);
        const qsizetype index =
            exactBudgetIndex(model_, recommendation.category, period.start, period.end);
        const bool changed =
            index >= 0 ? updateBudgetAmount(int(index), amount)
                       : createBudget(recommendation.category, amount, period.start, period.end);
        if (!changed) break;
        ++set;
    }
    return set;
}
