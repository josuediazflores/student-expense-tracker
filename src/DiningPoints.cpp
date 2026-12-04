#include "DiningPoints.h"

#include <algorithm>
#include <numeric>

namespace {
// Rounds n / d down, for d > 0, negative n included.
qint64 floorDiv(qint64 n, qint64 d) {
    const qint64 quotient = n / d;
    return n % d != 0 && n < 0 ? quotient - 1 : quotient;
}

// n / d to the nearest whole number, halves up, for d > 0.
qint64 nearestDiv(qint64 n, qint64 d) { return floorDiv(2 * n + d, 2 * d); }

// Entry indices in the order they apply: by date, and in list order on the same date.
QVector<qsizetype> applyOrder(const QVector<DiningEntry> &entries) {
    QVector<qsizetype> order(entries.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&entries](qsizetype a, qsizetype b) {
        return entries.at(a).date < entries.at(b).date;
    });
    return order;
}

bool countsForResident(const DiningQuarter &q, const DiningEntry &e) {
    return e.wallet == DiningWallet::Resident && e.date >= q.start && e.date <= q.end;
}

// Applies one counted Resident entry to the balance and returns the unlogged purchase it
// implies: what a balance update or adjustment finds missing below the logged balance, else 0.
qint64 applyResident(const DiningEntry &e, qint64 &balance) {
    switch (e.kind) {
    case DiningEntryKind::Purchase: balance -= e.cents; break;
    case DiningEntryKind::BalanceUpdate: {
        const qint64 unlogged = std::max<qint64>(0, balance - e.cents);
        balance = e.cents;
        return unlogged;
    }
    case DiningEntryKind::Adjustment:
        balance += e.cents;
        return std::max<qint64>(0, -e.cents);
    case DiningEntryKind::DiningPlusTopUp: break;
    }
    return 0;
}

void applyDiningPlus(const DiningEntry &e, qint64 &balance) {
    switch (e.kind) {
    case DiningEntryKind::DiningPlusTopUp:
    case DiningEntryKind::Adjustment: balance += e.cents; break;
    case DiningEntryKind::Purchase: balance -= e.cents; break;
    case DiningEntryKind::BalanceUpdate: balance = e.cents; break;
    }
}

qint64 openingCents(const DiningQuarter &q) { return q.startingCents + q.carriedCents; }
}  // namespace

qint64 diningBalanceCents(const DiningQuarter &q, const QVector<DiningEntry> &entries,
                          const QDate &asOf) {
    qint64 balance = openingCents(q);
    for (qsizetype index : applyOrder(entries)) {
        const DiningEntry &e = entries.at(index);
        if (countsForResident(q, e) && e.date <= asOf) applyResident(e, balance);
    }
    return balance;
}

QVector<qint64> diningUnloggedCents(const DiningQuarter &q, const QVector<DiningEntry> &entries) {
    QVector<qint64> unlogged(entries.size(), 0);
    qint64 balance = openingCents(q);
    for (qsizetype index : applyOrder(entries)) {
        const DiningEntry &e = entries.at(index);
        if (countsForResident(q, e)) unlogged[index] = applyResident(e, balance);
    }
    return unlogged;
}

qint64 diningPlusBalanceCents(const QVector<DiningEntry> &entries, const QDate &asOf) {
    qint64 balance = 0;
    for (qsizetype index : applyOrder(entries)) {
        const DiningEntry &e = entries.at(index);
        if (e.wallet == DiningWallet::DiningPlus && e.date <= asOf) applyDiningPlus(e, balance);
    }
    return balance;
}

QVector<DiningEntry> diningUpdatesAsAdjustments(const QVector<DiningQuarter> &quarters,
                                                const QVector<DiningEntry> &entries) {
    QVector<DiningEntry> out = entries;
    QVector<qint64> residentBalances;  // one running balance per quarter
    for (const DiningQuarter &q : quarters) residentBalances.append(openingCents(q));
    qint64 plusBalance = 0;
    for (qsizetype index : applyOrder(entries)) {
        const DiningEntry &e = entries.at(index);
        qint64 *balance = nullptr;
        if (e.wallet == DiningWallet::DiningPlus) {
            balance = &plusBalance;
        } else {
            for (qsizetype i = 0; i < quarters.size() && !balance; ++i)
                if (countsForResident(quarters.at(i), e)) balance = &residentBalances[i];
        }
        if (e.kind == DiningEntryKind::BalanceUpdate) {
            DiningEntry &adjustment = out[index];
            adjustment.kind = DiningEntryKind::Adjustment;
            adjustment.place.clear();
            adjustment.cents = balance ? e.cents - *balance : 0;
        }
        if (!balance) continue;
        if (e.wallet == DiningWallet::DiningPlus) applyDiningPlus(e, *balance);
        else applyResident(e, *balance);
    }
    return out;
}

std::optional<QString> diningCarryOverInto(const DiningQuarter &q) {
    const bool fall = q.name.startsWith(QStringLiteral("Fall"), Qt::CaseInsensitive);
    const bool winter = q.name.startsWith(QStringLiteral("Winter"), Qt::CaseInsensitive);
    if (q.plan == QStringLiteral("Law")) {
        if (fall) return QStringLiteral("Spring");
        return std::nullopt;
    }
    if (q.plan != QStringLiteral("Preferred") && q.plan != QStringLiteral("Basic") &&
        q.plan != QStringLiteral("Junior/Senior") && q.plan != QStringLiteral("Apartment") &&
        q.plan != QStringLiteral("Grad"))
        return std::nullopt;
    if (fall) return QStringLiteral("Winter");
    if (winter) return QStringLiteral("Spring");
    return std::nullopt;
}

bool diningQuarterCarriesOver(const DiningQuarter &q) { return diningCarryOverInto(q).has_value(); }

std::optional<qint64> diningCarryOverCents(const DiningQuarter &previous,
                                           const QVector<DiningEntry> &entries,
                                           const QDate &newStart) {
    const qint64 gap = previous.end.daysTo(newStart);
    if (!diningQuarterCarriesOver(previous) || gap < 1 || gap > kDiningCarryWindowDays)
        return std::nullopt;
    const qint64 finalBalance = diningBalanceCents(previous, entries, previous.end);
    return std::clamp<qint64>(finalBalance, 0, kDiningCarryCapCents);
}

DiningPace diningPace(const DiningQuarter &q, const QVector<DiningEntry> &entries,
                      const QDate &today) {
    DiningPace pace;
    pace.openingCents = openingCents(q);
    const qint64 span = q.start.daysTo(q.end);  // days from start to end
    pace.quarterDays = static_cast<int>(span + 1);
    if (today < q.start) {
        pace.daysLeft = pace.quarterDays;
        pace.scuLineCents = pace.openingCents;
    } else if (today > q.end) {
        pace.daysElapsed = pace.quarterDays;
    } else {
        pace.daysElapsed = static_cast<int>(q.start.daysTo(today) + 1);
        pace.daysLeft = static_cast<int>(today.daysTo(q.end) + 1);
        // A one-day quarter has no distance to fall over, so its line is already at 0.
        if (span > 0) pace.scuLineCents = pace.openingCents * today.daysTo(q.end) / span;
    }

    // The balance and the chart in one walk: the entries that apply by the end of each day.
    const QVector<qsizetype> order = applyOrder(entries);
    qsizetype next = 0;
    qint64 balance = pace.openingCents;
    const auto applyThrough = [&](const QDate &day) {
        for (; next < order.size() && entries.at(order.at(next)).date <= day; ++next) {
            const DiningEntry &e = entries.at(order.at(next));
            if (countsForResident(q, e)) applyResident(e, balance);
        }
    };
    const QDate lastDay = std::min(today, q.end);
    for (QDate day = q.start; day <= lastDay; day = day.addDays(1)) {
        applyThrough(day);
        pace.dailyBalanceCents.append(balance);
    }
    applyThrough(today);
    pace.balanceCents = balance;

    if (pace.daysLeft > 0)
        pace.safePerDayCents = std::max<qint64>(0, balance - q.setAsideCents) / pace.daysLeft;

    if (pace.daysElapsed > kDiningPaceWarmupDays) {
        const qint64 used = pace.openingCents - balance;
        if (used <= 0) {
            // The balance went up (an update above the opening): no pace, nothing runs out.
            pace.yourPerDayCents = 0;
            pace.projectedEndCents = balance;
        } else {
            pace.yourPerDayCents = nearestDiv(used, pace.daysElapsed);
            pace.projectedEndCents =
                nearestDiv(balance * pace.daysElapsed - used * pace.daysLeft, pace.daysElapsed);
            // Already below zero means it ran out by today, not on a day in the past.
            const qint64 daysLasting =
                std::max<qint64>(0, floorDiv(balance * pace.daysElapsed, used));
            const QDate runsOut = today.addDays(daysLasting);
            if (runsOut <= q.end) pace.runsOutOn = runsOut;
        }
    }

    // A one-day quarter's week is the whole opening, so a 0 balance is not behind its line.
    const qint64 week = span > 0 ? pace.openingCents * kDiningWatchDays / span : pace.openingCents;
    // Before the start and after the end this still holds: nothing runs out then, and the
    // balance can only fall below the line by being below zero.
    if (balance < 0 || (pace.runsOutOn && pace.runsOutOn->daysTo(q.end) > kDiningOverDaysEarly))
        pace.status = DiningStatus::Over;
    else if (pace.runsOutOn || balance < pace.scuLineCents - week)
        pace.status = DiningStatus::Watch;

    pace.carriesOver = diningQuarterCarriesOver(q);
    const std::optional<qint64> endBalance = today > q.end ? std::optional<qint64>(balance)
                                                           : pace.projectedEndCents;
    if (endBalance) {
        const qint64 kept = pace.carriesOver ? kDiningCarryCapCents : 0;
        pace.pointsLostCents = std::max<qint64>(0, *endBalance - kept);
    }
    return pace;
}

const DiningQuarter *diningQuarterHolding(const QVector<DiningQuarter> &quarters, const QDate &date) {
    for (const DiningQuarter &q : quarters)
        if (q.start <= date && date <= q.end) return &q;
    return nullptr;
}

std::optional<qint64> diningWalletBalanceCents(const QVector<DiningQuarter> &quarters,
                                               const QVector<DiningEntry> &ledger,
                                               DiningWallet wallet, const QDate &date) {
    if (wallet == DiningWallet::DiningPlus) return diningPlusBalanceCents(ledger, date);
    const DiningQuarter *q = diningQuarterHolding(quarters, date);
    if (!q) return std::nullopt;
    return diningBalanceCents(*q, ledger, date);
}

QString diningDateProblem(const QVector<DiningQuarter> &quarters, DiningWallet wallet,
                          const QDate &date) {
    if (wallet == DiningWallet::DiningPlus) return QString();
    if (quarters.isEmpty()) return QStringLiteral("Set up your quarter first.");
    if (diningQuarterHolding(quarters, date)) return QString();
    return QStringLiteral("That date is outside your quarter.");
}

qint64 wholePoints(qint64 cents) { return qRound64(static_cast<double>(cents) / 100.0); }

std::optional<DiningEntry> diningBalanceAdjustment(const QVector<DiningQuarter> &quarters,
                                                   const QVector<DiningEntry> &ledger,
                                                   DiningWallet wallet, const QDate &date,
                                                   qint64 typedCents, QString *error) {
    *error = diningDateProblem(quarters, wallet, date);
    if (!error->isEmpty()) return std::nullopt;
    const qint64 before = *diningWalletBalanceCents(quarters, ledger, wallet, date);
    return DiningEntry{wallet, DiningEntryKind::Adjustment, date, typedCents - before, QString()};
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
