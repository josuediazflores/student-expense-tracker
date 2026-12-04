// The dining rules that moved into DiningPoints.h: wholePoints, diningQuarterHolding,
// diningWalletBalanceCents, diningDateProblem, diningBalanceAdjustment and currentDiningQuarter.
// Expected values come from the controller helpers they replace (wholePoints, quarterHolding,
// balanceAtEndOf, diningDateProblem, balanceAdjustment, ControllerFormat::currentDiningQuarter).
// Includes Model headers only.
#include "doctest.h"

#include "DiningPoints.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <optional>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

DiningQuarter quarter(const QString &name, const QDate &start, const QDate &end, qint64 startingCents) {
    DiningQuarter q;
    q.name = name;
    q.plan = QStringLiteral("Preferred");
    q.start = start;
    q.end = end;
    q.startingCents = startingCents;
    return q;
}

// Fall 2026 (1,000 points) and Winter 2027 (500 points), with a gap between them.
DiningQuarter fall() { return quarter(QStringLiteral("Fall 2026"), d(2026, 9, 21), d(2026, 12, 11), 100000); }
DiningQuarter winter() { return quarter(QStringLiteral("Winter 2027"), d(2027, 1, 4), d(2027, 3, 20), 50000); }

DiningEntry entry(DiningWallet wallet, DiningEntryKind kind, const QDate &date, qint64 cents) {
    return {wallet, kind, date, cents, QString()};
}

const QString kSetUp = QStringLiteral("Set up your quarter first.");
const QString kOutside = QStringLiteral("That date is outside your quarter.");
}  // namespace

// ---- wholePoints -----------------------------------------------------------------------------

TEST_CASE("model rules wholePoints rounds cents to the nearest whole point") {
    CHECK(wholePoints(0) == 0);
    CHECK(wholePoints(100) == 1);
    CHECK(wholePoints(149) == 1);
    CHECK(wholePoints(49) == 0);
    CHECK(wholePoints(99) == 1);
    CHECK(wholePoints(1234567) == 12346);
}

TEST_CASE("model rules wholePoints rounds a half up for positive values") {
    CHECK(wholePoints(150) == 2);
    CHECK(wholePoints(250) == 3);
    CHECK(wholePoints(50) == 1);
}

TEST_CASE("model rules wholePoints rounds a half away from zero for negative values") {
    CHECK(wholePoints(-150) == -2);
    CHECK(wholePoints(-250) == -3);
    CHECK(wholePoints(-149) == -1);
    CHECK(wholePoints(-49) == 0);
    CHECK(wholePoints(-100) == -1);
}

// ---- diningQuarterHolding --------------------------------------------------------------------

TEST_CASE("model rules diningQuarterHolding finds the quarter that holds a date, edges included") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK(diningQuarterHolding(quarters, d(2026, 10, 5)) == &quarters.at(0));
    CHECK(diningQuarterHolding(quarters, d(2026, 9, 21)) == &quarters.at(0));
    CHECK(diningQuarterHolding(quarters, d(2026, 12, 11)) == &quarters.at(0));
    CHECK(diningQuarterHolding(quarters, d(2027, 2, 1)) == &quarters.at(1));
}

TEST_CASE("model rules diningQuarterHolding returns nothing between or outside quarters") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK(diningQuarterHolding(quarters, d(2026, 9, 20)) == nullptr);
    CHECK(diningQuarterHolding(quarters, d(2026, 12, 12)) == nullptr);
    CHECK(diningQuarterHolding(quarters, d(2027, 3, 21)) == nullptr);
}

TEST_CASE("model rules diningQuarterHolding returns nothing with no quarters") {
    CHECK(diningQuarterHolding(QVector<DiningQuarter>(), d(2026, 10, 5)) == nullptr);
}

// ---- diningWalletBalanceCents ----------------------------------------------------------------

TEST_CASE("model rules diningWalletBalanceCents for Resident is the balance of the quarter holding the date") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    const QVector<DiningEntry> ledger{
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2026, 10, 1), 2500),
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2026, 10, 8), 1000),
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2027, 1, 5), 700)};

    // Fall: 100000 - 2500 at Oct 1, then - 1000 at Oct 8. Winter ignores Fall's entries.
    CHECK(diningWalletBalanceCents(quarters, ledger, DiningWallet::Resident, d(2026, 9, 30)) == 100000);
    CHECK(diningWalletBalanceCents(quarters, ledger, DiningWallet::Resident, d(2026, 10, 1)) == 97500);
    CHECK(diningWalletBalanceCents(quarters, ledger, DiningWallet::Resident, d(2026, 10, 10)) == 96500);
    CHECK(diningWalletBalanceCents(quarters, ledger, DiningWallet::Resident, d(2027, 1, 4)) == 50000);
    CHECK(diningWalletBalanceCents(quarters, ledger, DiningWallet::Resident, d(2027, 1, 5)) == 49300);
}

TEST_CASE("model rules diningWalletBalanceCents for Resident is nothing when no quarter holds the date") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK_FALSE(diningWalletBalanceCents(quarters, {}, DiningWallet::Resident, d(2026, 12, 20)).has_value());
    CHECK_FALSE(diningWalletBalanceCents(QVector<DiningQuarter>(), {}, DiningWallet::Resident,
                                         d(2026, 10, 5)).has_value());
}

TEST_CASE("model rules diningWalletBalanceCents for Dining Plus is its balance overall, quarters or not") {
    const QVector<DiningEntry> ledger{
        entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2026, 10, 1), 5000),
        entry(DiningWallet::DiningPlus, DiningEntryKind::Purchase, d(2026, 10, 5), 1200),
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2026, 10, 6), 2500)};

    CHECK(diningWalletBalanceCents({}, ledger, DiningWallet::DiningPlus, d(2026, 9, 30)) == 0);
    CHECK(diningWalletBalanceCents({}, ledger, DiningWallet::DiningPlus, d(2026, 10, 3)) == 5000);
    CHECK(diningWalletBalanceCents({}, ledger, DiningWallet::DiningPlus, d(2026, 10, 10)) == 3800);
    // The same answer when quarters exist and none holds the date.
    CHECK(diningWalletBalanceCents(QVector<DiningQuarter>{fall()}, ledger, DiningWallet::DiningPlus,
                                   d(2027, 6, 1)) == 3800);
}

// ---- diningDateProblem -----------------------------------------------------------------------

TEST_CASE("model rules diningDateProblem asks a Resident entry with no quarters to set one up first") {
    CHECK(diningDateProblem(QVector<DiningQuarter>(), DiningWallet::Resident, d(2026, 10, 5)) == kSetUp);
}

TEST_CASE("model rules diningDateProblem refuses a Resident date outside every quarter") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2026, 9, 20)) == kOutside);
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2026, 12, 20)) == kOutside);
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2027, 3, 21)) == kOutside);
}

TEST_CASE("model rules diningDateProblem accepts a Resident date inside a quarter, edges included") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2026, 9, 21)).isEmpty());
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2026, 10, 5)).isEmpty());
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2026, 12, 11)).isEmpty());
    CHECK(diningDateProblem(quarters, DiningWallet::Resident, d(2027, 3, 20)).isEmpty());
}

TEST_CASE("model rules diningDateProblem never refuses Dining Plus, which does not expire") {
    CHECK(diningDateProblem(QVector<DiningQuarter>(), DiningWallet::DiningPlus, d(2026, 10, 5)) == QString());
    CHECK(diningDateProblem(QVector<DiningQuarter>{fall()}, DiningWallet::DiningPlus, d(2030, 1, 1)) == QString());
}

// ---- diningBalanceAdjustment -----------------------------------------------------------------

TEST_CASE("model rules diningBalanceAdjustment is the change that makes a Resident balance read the typed points") {
    const QVector<DiningQuarter> quarters{fall()};
    const QVector<DiningEntry> ledger{
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2026, 10, 1), 2500)};
    QString error;

    // The balance at the end of Oct 10 is 97500; typing 90000 asks for a change of -7500.
    const std::optional<DiningEntry> down =
        diningBalanceAdjustment(quarters, ledger, DiningWallet::Resident, d(2026, 10, 10), 90000, &error);
    REQUIRE(down.has_value());
    CHECK(down->wallet == DiningWallet::Resident);
    CHECK(down->kind == DiningEntryKind::Adjustment);
    CHECK(down->date == d(2026, 10, 10));
    CHECK(down->cents == -7500);
    CHECK(down->place.isEmpty());

    const std::optional<DiningEntry> up =
        diningBalanceAdjustment(quarters, ledger, DiningWallet::Resident, d(2026, 10, 10), 120000, &error);
    REQUIRE(up.has_value());
    CHECK(up->cents == 22500);
}

TEST_CASE("model rules diningBalanceAdjustment measures the balance at the end of the date, not today") {
    const QVector<DiningQuarter> quarters{fall()};
    const QVector<DiningEntry> ledger{
        entry(DiningWallet::Resident, DiningEntryKind::Purchase, d(2026, 10, 1), 2500)};
    QString error;

    // On Sep 30 the Oct 1 purchase has not happened yet: the balance is 100000.
    const std::optional<DiningEntry> before =
        diningBalanceAdjustment(quarters, ledger, DiningWallet::Resident, d(2026, 9, 30), 90000, &error);
    REQUIRE(before.has_value());
    CHECK(before->cents == -10000);
}

TEST_CASE("model rules diningBalanceAdjustment is zero when the typed points already match") {
    const QVector<DiningQuarter> quarters{fall()};
    QString error;
    const std::optional<DiningEntry> same =
        diningBalanceAdjustment(quarters, {}, DiningWallet::Resident, d(2026, 10, 10), 100000, &error);
    REQUIRE(same.has_value());
    CHECK(same->cents == 0);
}

TEST_CASE("model rules diningBalanceAdjustment for Dining Plus needs no quarter") {
    const QVector<DiningEntry> ledger{
        entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2026, 10, 1), 5000),
        entry(DiningWallet::DiningPlus, DiningEntryKind::Purchase, d(2026, 10, 5), 1200)};
    QString error;

    // The Dining Plus balance at the end of Oct 10 is 3800; typing 8000 asks for +4200.
    const std::optional<DiningEntry> adjustment = diningBalanceAdjustment(
        QVector<DiningQuarter>(), ledger, DiningWallet::DiningPlus, d(2026, 10, 10), 8000, &error);
    REQUIRE(adjustment.has_value());
    CHECK(adjustment->wallet == DiningWallet::DiningPlus);
    CHECK(adjustment->kind == DiningEntryKind::Adjustment);
    CHECK(adjustment->date == d(2026, 10, 10));
    CHECK(adjustment->cents == 4200);
    CHECK(adjustment->place.isEmpty());
}

TEST_CASE("model rules diningBalanceAdjustment refuses a Resident date with no quarters, saying why") {
    QString error;
    const std::optional<DiningEntry> adjustment = diningBalanceAdjustment(
        QVector<DiningQuarter>(), {}, DiningWallet::Resident, d(2026, 10, 10), 90000, &error);
    CHECK_FALSE(adjustment.has_value());
    CHECK(error == kSetUp);
}

TEST_CASE("model rules diningBalanceAdjustment refuses a Resident date outside every quarter, saying why") {
    QString error;
    const std::optional<DiningEntry> adjustment = diningBalanceAdjustment(
        QVector<DiningQuarter>{fall()}, {}, DiningWallet::Resident, d(2026, 12, 20), 90000, &error);
    CHECK_FALSE(adjustment.has_value());
    CHECK(error == kOutside);
}

// ---- currentDiningQuarter --------------------------------------------------------------------

TEST_CASE("model rules currentDiningQuarter is the quarter that holds today, edges included") {
    const QVector<DiningQuarter> quarters{fall(), winter()};
    CHECK(currentDiningQuarter(quarters, d(2026, 10, 5)) == std::optional<qsizetype>(0));
    CHECK(currentDiningQuarter(quarters, d(2026, 9, 21)) == std::optional<qsizetype>(0));
    CHECK(currentDiningQuarter(quarters, d(2026, 12, 11)) == std::optional<qsizetype>(0));
    CHECK(currentDiningQuarter(quarters, d(2027, 1, 4)) == std::optional<qsizetype>(1));
}

TEST_CASE("model rules currentDiningQuarter prefers the upcoming quarter over the ended one between terms") {
    // Dec 20 is after Fall ended and before Winter starts: Winter wins, in either list order.
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{fall(), winter()}, d(2026, 12, 20)) ==
          std::optional<qsizetype>(1));
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{winter(), fall()}, d(2026, 12, 20)) ==
          std::optional<qsizetype>(0));
}

TEST_CASE("model rules currentDiningQuarter picks the soonest of several upcoming quarters") {
    const DiningQuarter spring = quarter(QStringLiteral("Spring 2027"), d(2027, 3, 29), d(2027, 6, 10), 50000);
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{spring, winter()}, d(2026, 12, 20)) ==
          std::optional<qsizetype>(1));
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{spring, winter()}, d(2026, 1, 1)) ==
          std::optional<qsizetype>(1));
}

TEST_CASE("model rules currentDiningQuarter picks the latest of several ended quarters when none is upcoming") {
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{fall(), winter()}, d(2027, 4, 1)) ==
          std::optional<qsizetype>(1));
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{winter(), fall()}, d(2027, 4, 1)) ==
          std::optional<qsizetype>(0));
}

TEST_CASE("model rules currentDiningQuarter shows the only quarter even when it has ended") {
    CHECK(currentDiningQuarter(QVector<DiningQuarter>{fall()}, d(2026, 12, 20)) ==
          std::optional<qsizetype>(0));
}

TEST_CASE("model rules currentDiningQuarter is nothing with no quarters") {
    CHECK_FALSE(currentDiningQuarter(QVector<DiningQuarter>(), d(2026, 10, 5)).has_value());
}
