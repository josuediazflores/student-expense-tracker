// Budget and bill alerts for one day, and the memory helpers that go with them. The View only
// lays out what BudgetController::alerts returns.
#include "BudgetAlerts.h"

#include "BudgetController.h"
#include "BudgetDecisions.h"
#include "BudgetModel.h"
#include "ControllerFormat.h"
#include "DecimalCents.h"

#include <QSet>

#include <algorithm>
#include <optional>

using namespace ControllerFormat;

namespace {
const QString kDot = QStringLiteral(" · ");
const QString kMemoryDateFormat = QStringLiteral("yyyy-MM-dd");
// Bills alert from today through this many days later.
constexpr int kBillAlertDays = 2;

QString isoDate(const QDate &date) { return date.toString(kMemoryDateFormat); }

// An alert plus what orders it among its kind.
struct Ranked {
    BudgetAlert alert;
    QString name;
    DecimalCents over;  // Passed: spent - limit, 0 when exactly used
    int percent = 0;    // Nearing: floor of spent * 100 / limit
};

bool nameFirst(const Ranked &a, const Ranked &b) {
    return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
}

// floor(spent * 100 / limit) for 0 <= spent < limit, exact: 99.99 of 100 is 99, never 100.
int percentUsed(const DecimalCents &spent, const DecimalCents &limit) {
    // fromDollars shifts the decimal point two places, so this is spent * 100 with no rounding.
    const DecimalCents spentTimes100 = DecimalCents::fromDollars(spent.toString()).value();
    DecimalCents bound;
    int percent = 0;
    while (!(spentTimes100 < bound + limit)) {
        bound = bound + limit;
        ++percent;
    }
    return percent;
}

BudgetAlert passedAlert(const Budget &budget, const QString &range, const DecimalCents &spent) {
    const DecimalCents limit(budget.amountCents);
    const QString limitText = formatMoney(limit);
    const bool used = spent == limit;
    const QString over = formatMoney(spent - limit);
    BudgetAlert alert;
    alert.kind = AlertKind::Passed;
    alert.key = QStringLiteral("over|%1|%2").arg(budget.category, range);
    alert.until = budget.endDate;
    if (used) {
        alert.amount = QStringLiteral("$0.00 left");
        alert.statusText = QStringLiteral("Used up");
        alert.text = budget.category + kDot + QStringLiteral("all of its %1 budget used").arg(limitText);
        alert.notifyTitle = QStringLiteral("%1 has used all of its budget").arg(budget.category);
        alert.notifyBody = QStringLiteral("$0.00 left of its %1 budget.").arg(limitText);
    } else {
        alert.amount = QStringLiteral("%1 over").arg(over);
        alert.statusText = QStringLiteral("Over");
        alert.text = budget.category + kDot + QStringLiteral("over its %1 budget").arg(limitText);
        alert.notifyTitle = QStringLiteral("%1 is over budget").arg(budget.category);
        alert.notifyBody = QStringLiteral("%1 over its %2 budget.").arg(over, limitText);
    }
    return alert;
}

BudgetAlert nearingAlert(const Budget &budget, const QString &range, const DecimalCents &spent,
                         int percent, int threshold) {
    const DecimalCents limit(budget.amountCents);
    const QString left = formatMoney(limit - spent);
    BudgetAlert alert;
    alert.kind = AlertKind::Nearing;
    alert.key = QStringLiteral("near|%1|%2").arg(budget.category, range);
    alert.until = budget.endDate;
    alert.amount = QStringLiteral("%1 left").arg(left);
    alert.statusText = QStringLiteral("Watch");
    alert.text = budget.category + kDot +
                 QStringLiteral("%1% used, past your %2% alert").arg(percent).arg(threshold);
    alert.notifyTitle = QStringLiteral("%1 is at %2% of its budget").arg(budget.category).arg(percent);
    alert.notifyBody = QStringLiteral("%1 left of %2. You set alerts at %3%.")
                           .arg(left, formatMoney(limit))
                           .arg(threshold);
    return alert;
}

// The alert for a budget active today, or none when nothing is spent or the share is under the
// threshold. Compared exactly, so a fraction of a cent counts.
std::optional<Ranked> categoryAlert(const Budget &budget, const QVector<Expense> &expenses,
                                    int threshold) {
    const DecimalCents spent = standingOf(budget, expenses).spent;
    if (!(DecimalCents() < spent)) return std::nullopt;
    const QString range = isoDate(budget.startDate) + QLatin1Char('|') + isoDate(budget.endDate);
    Ranked ranked;
    ranked.name = budget.category;
    const DecimalCents limit(budget.amountCents);
    if (spent >= limit) {
        ranked.over = spent - limit;
        ranked.alert = passedAlert(budget, range, spent);
        return ranked;
    }
    // spent * 100 >= limit * threshold exactly when the floored share reaches the threshold.
    ranked.percent = percentUsed(spent, limit);
    if (ranked.percent < threshold) return std::nullopt;
    ranked.alert = nearingAlert(budget, range, spent, ranked.percent, threshold);
    return ranked;
}

Ranked billAlert(const FixedBill &bill, const QDate &due, const QDate &today) {
    const qint64 days = today.daysTo(due);
    const QString when = days == 0   ? QStringLiteral("today")
                         : days == 1 ? QStringLiteral("tomorrow")
                                     : weekdayDate(due);
    const QString amount = formatMoney(DecimalCents(bill.amountCents));
    Ranked ranked;
    ranked.name = bill.name;
    ranked.alert.kind = AlertKind::BillDue;
    ranked.alert.key =
        QStringLiteral("bill|%1|%2|%3").arg(bill.name).arg(bill.amountCents).arg(isoDate(due));
    ranked.alert.until = due;
    ranked.alert.amount = amount;
    ranked.alert.text = bill.name + kDot + QStringLiteral("due ") + when;
    ranked.alert.statusText = QStringLiteral("Bill due");
    ranked.alert.notifyTitle = QStringLiteral("%1 is due %2").arg(bill.name, when);
    ranked.alert.notifyBody = QStringLiteral("%1, due %2.").arg(amount, weekdayDate(due));
    return ranked;
}

// Orders by name first, then stably by `before`, so ties stay A-Z.
void appendSorted(QVector<BudgetAlert> *out, QVector<Ranked> ranked,
                  bool (*before)(const Ranked &, const Ranked &)) {
    std::stable_sort(ranked.begin(), ranked.end(), nameFirst);
    std::stable_sort(ranked.begin(), ranked.end(), before);
    for (const Ranked &r : ranked) out->append(r.alert);
}
}  // namespace

int validAlertPercent(int percent) {
    return percent >= kMinAlertPercent && percent <= kMaxAlertPercent ? percent : kDefaultAlertPercent;
}

QString alertMemoryEntry(const BudgetAlert &alert) {
    return isoDate(alert.until) + QLatin1Char(' ') + alert.key;
}

QStringList forgetEndedAlerts(const QStringList &entries, const QDate &today) {
    QStringList kept;
    for (const QString &entry : entries) {
        const QDate until = QDate::fromString(entry.section(QLatin1Char(' '), 0, 0), kMemoryDateFormat);
        if (until.isValid() && until >= today) kept.append(entry);
    }
    return kept;
}

QVector<BudgetAlert> alertsNotIn(const QVector<BudgetAlert> &alerts, const QStringList &entries) {
    const QSet<QString> remembered(entries.cbegin(), entries.cend());
    QVector<BudgetAlert> rest;
    for (const BudgetAlert &alert : alerts) {
        if (!remembered.contains(alertMemoryEntry(alert))) rest.append(alert);
    }
    return rest;
}

QVector<BudgetAlert> BudgetController::alerts(const QDate &today, int thresholdPercent) const {
    const int threshold = validAlertPercent(thresholdPercent);
    QVector<Ranked> passed;
    QVector<Ranked> bills;
    QVector<Ranked> nearing;

    for (const Budget &budget : model_.budgets()) {
        if (today < budget.startDate || today > budget.endDate) continue;
        if (const std::optional<Ranked> ranked = categoryAlert(budget, model_.expenses(), threshold))
            (ranked->alert.kind == AlertKind::Passed ? passed : nearing).append(*ranked);
    }

    if (model_.incomePlan()) {
        for (const FixedBill &bill : model_.incomePlan()->bills) {
            if (!bill.dueDay) continue;
            const QDate due = nextDueDate(*bill.dueDay, today);
            if (today.daysTo(due) <= kBillAlertDays) bills.append(billAlert(bill, due, today));
        }
    }

    QVector<BudgetAlert> result;
    appendSorted(&result, passed, [](const Ranked &a, const Ranked &b) { return a.over > b.over; });
    appendSorted(&result, bills,
                 [](const Ranked &a, const Ranked &b) { return a.alert.until < b.alert.until; });
    appendSorted(&result, nearing,
                 [](const Ranked &a, const Ranked &b) { return a.percent > b.percent; });
    return result;
}
