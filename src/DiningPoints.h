#pragma once

// SCU dining points: a quarter's Resident points, the Dining Plus wallet beside them, and the
// pace math the Dining page and Home card show. Pure functions of the saved data and a day.

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

enum class DiningWallet { Resident, DiningPlus };
// BalanceUpdate is only read from files saved before adjustments; Adjustment's cents is a signed change.
enum class DiningEntryKind { Purchase, BalanceUpdate, DiningPlusTopUp, Adjustment };
enum class DiningStatus { OnTrack, Watch, Over };

constexpr qsizetype maxDiningPlaceLength = 40;
constexpr qsizetype maxDiningQuarterNameLength = 40;
constexpr qint64 kDiningCarryCapCents = 10000;   // 100 points carry into the next term
constexpr int kDiningPaceWarmupDays = 3;         // your pace is hidden while daysElapsed <= this
constexpr int kDiningOverDaysEarly = 3;          // Over: runs out more than this many days early
constexpr int kDiningWatchDays = 7;              // Watch: more than this many days of SCU pace behind
constexpr int kDiningHeadsUpDays = 21;           // Heads up shows only in the last 21 days
constexpr int kDiningCarryWindowDays = 30;       // carry-over fills in within 30 days of the old end

struct DiningQuarter {
    QString name;  // trimmed, 1 to maxDiningQuarterNameLength characters
    QString plan;  // Preferred, Basic, Junior/Senior, Apartment, Grad, Law or Custom
    QDate start, end;  // both days are in the quarter
    qint64 startingCents = 0, carriedCents = 0, setAsideCents = 0;
};

struct DiningEntry {
    DiningWallet wallet = DiningWallet::Resident;
    DiningEntryKind kind = DiningEntryKind::Purchase;
    QDate date;
    qint64 cents = 0;  // a purchase or top-up amount, the balance an update sets, or an adjustment's change
    QString place;     // trimmed, at most maxDiningPlaceLength; empty when none was given
};

struct DiningPace {
    qint64 openingCents = 0;      // startingCents + carriedCents
    qint64 balanceCents = 0;      // Resident points left after every entry dated <= today
    int quarterDays = 0;          // start..end, both counted
    int daysElapsed = 0;          // start..today, both counted, clamped to 0..quarterDays
    int daysLeft = 0;             // today..end, both counted; quarterDays before the start; 0 after the end
    qint64 safePerDayCents = 0;   // max(0, balance - setAside) / daysLeft, rounded down; 0 when daysLeft == 0
    std::optional<qint64> yourPerDayCents;   // used / daysElapsed, nearest cent; empty while daysElapsed <= 3
    std::optional<qint64> projectedEndCents; // balance - used * daysLeft / daysElapsed, nearest cent; empty with yourPerDay
    std::optional<QDate> runsOutOn;          // today + floor(balance * daysElapsed / used) days, when that is on or before end; else empty
    qint64 scuLineCents = 0;      // opening * (days from today to end) / (days from start to end), rounded down; opening before the start, 0 after the end
    DiningStatus status = DiningStatus::OnTrack;
    bool carriesOver = false;     // diningQuarterCarriesOver(q)
    qint64 pointsLostCents = 0;   // what the end of the quarter takes away; 0 without a projection
    QVector<qint64> dailyBalanceCents;  // end-of-day balance for each day start..min(today, end); empty before the start
};

DiningPace diningPace(const DiningQuarter &q, const QVector<DiningEntry> &entries, const QDate &today);
// Resident balance at the end of asOf: only Resident entries dated start..asOf count.
qint64 diningBalanceCents(const DiningQuarter &q, const QVector<DiningEntry> &entries, const QDate &asOf);
// For each entry (same index): the unlogged purchase a Resident BalanceUpdate or negative
// Adjustment implies, else 0.
QVector<qint64> diningUnloggedCents(const DiningQuarter &q, const QVector<DiningEntry> &entries);
// Dining Plus never expires: top-ups minus Dining Plus purchases plus adjustments; a Dining Plus
// BalanceUpdate resets it. Entries dated <= asOf.
qint64 diningPlusBalanceCents(const QVector<DiningEntry> &entries, const QDate &asOf);
// The same entries, same order, with each BalanceUpdate turned into the Adjustment that gives the
// same balance: its typed balance minus the balance just before it, walking in apply order.
// Resident: in the quarter holding its date, 0 when none does; Dining Plus: over all its entries.
QVector<DiningEntry> diningUpdatesAsAdjustments(const QVector<DiningQuarter> &quarters,
                                                const QVector<DiningEntry> &entries);
// The term a quarter's leftover points roll into, up to 100 of them: "Winter" after a Fall quarter
// and "Spring" after a Winter one on Preferred, Basic, Junior/Senior, Apartment and Grad, and
// "Spring" after a Law Fall semester. Names match by their start, in any case. Empty when every
// point left at the end is lost: Spring, any Custom term, a Law term not named Fall, other names.
std::optional<QString> diningCarryOverInto(const DiningQuarter &q);
// True when diningCarryOverInto(q) names a term: some of the points left at the end carry over.
bool diningQuarterCarriesOver(const DiningQuarter &q);
// The carried points a quarter starting on newStart gets from previous: min(100 points, max(0, previous's balance at its end))
// when previous carries over and newStart is 1..30 days after previous.end; otherwise empty.
std::optional<qint64> diningCarryOverCents(const DiningQuarter &previous, const QVector<DiningEntry> &entries, const QDate &newStart);
// The quarter holding date, or nothing.
const DiningQuarter *diningQuarterHolding(const QVector<DiningQuarter> &quarters, const QDate &date);
// A wallet's balance at the end of date from these ledger entries: Dining Plus overall, Resident
// in the quarter holding date (nothing when no quarter holds it).
std::optional<qint64> diningWalletBalanceCents(const QVector<DiningQuarter> &quarters,
                                               const QVector<DiningEntry> &ledger,
                                               DiningWallet wallet, const QDate &date);
// Why an entry on this date is refused, or empty when it may be saved. Dining Plus never
// expires, so only Resident entries need a quarter.
QString diningDateProblem(const QVector<DiningQuarter> &quarters, DiningWallet wallet,
                          const QDate &date);
// Cents as whole points, rounded to the nearest point.
qint64 wholePoints(qint64 cents);
// The adjustment that makes a wallet's balance at the end of date read typedCents, measured on
// these ledger entries. Empty, with the reason in *error, when diningDateProblem refuses the date.
std::optional<DiningEntry> diningBalanceAdjustment(const QVector<DiningQuarter> &quarters,
                                                   const QVector<DiningEntry> &ledger,
                                                   DiningWallet wallet, const QDate &date,
                                                   qint64 typedCents, QString *error);
// The quarter the Dining page and Home card show: the one whose dates hold today, else the
// latest one that ended before today, else the earliest one that starts after today; empty
// with no quarters.
std::optional<qsizetype> currentDiningQuarter(const QVector<DiningQuarter> &quarters,
                                              const QDate &today);
