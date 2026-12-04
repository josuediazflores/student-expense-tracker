// Author: Huy Tran
// The dining points math: the balance, the safe and own pace, the projection, the status, the
// points lost at the end of a quarter and the carry-over into the next. Every expected value is
// worked out by hand beside it from docs/plans/dining-points.md ("Lane build spec"), and every
// date is fixed so no test depends on the day it runs.
#include "doctest.h"

#include "DiningPoints.h"

#include <QDate>
#include <QString>
#include <QVector>

namespace {
// The short quarter: Jan 4 to Jan 13 2027, 10 days (9 days from start to end).
QDate jan(int day) { return QDate(2027, 1, day); }

DiningQuarter quarter(qint64 starting, qint64 carried = 0, qint64 setAside = 0,
                      const QString &name = "Winter 2027", const QString &plan = "Preferred") {
    DiningQuarter q;
    q.name = name;
    q.plan = plan;
    q.start = jan(4);
    q.end = jan(13);
    q.startingCents = starting;
    q.carriedCents = carried;
    q.setAsideCents = setAside;
    return q;
}

// The long quarter: Jan 4 to Mar 15 2027, 71 days, exactly 70 days from start to end.
DiningQuarter longQuarter(qint64 starting) {
    DiningQuarter q = quarter(starting);
    q.end = QDate(2027, 3, 15);
    return q;
}

// Fall 2026: Sep 21 to Dec 11.
DiningQuarter fall(qint64 starting = 261700, const QString &plan = "Preferred") {
    DiningQuarter q = quarter(starting, 0, 0, "Fall 2026", plan);
    q.start = QDate(2026, 9, 21);
    q.end = QDate(2026, 12, 11);
    return q;
}

DiningEntry entry(DiningWallet wallet, DiningEntryKind kind, const QDate &date, qint64 cents) {
    DiningEntry e;
    e.wallet = wallet;
    e.kind = kind;
    e.date = date;
    e.cents = cents;
    return e;
}
DiningEntry buy(const QDate &d, qint64 c) { return entry(DiningWallet::Resident, DiningEntryKind::Purchase, d, c); }
DiningEntry setTo(const QDate &d, qint64 c) { return entry(DiningWallet::Resident, DiningEntryKind::BalanceUpdate, d, c); }
DiningEntry plusBuy(const QDate &d, qint64 c) { return entry(DiningWallet::DiningPlus, DiningEntryKind::Purchase, d, c); }
DiningEntry plusSetTo(const QDate &d, qint64 c) { return entry(DiningWallet::DiningPlus, DiningEntryKind::BalanceUpdate, d, c); }
DiningEntry topUp(const QDate &d, qint64 c) { return entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d, c); }

using Entries = QVector<DiningEntry>;
using Cents = QVector<qint64>;
}  // namespace

// ---- Balance and unlogged spending -----------------------------------------------------

TEST_CASE("the balance is the opening points, carried ones included, minus each purchase") {
    const DiningQuarter q = quarter(100000, 5000);  // 1000.00 + 50.00 carried = 1050.00
    const Entries entries{buy(jan(5), 1250), buy(jan(6), 3000)};
    CHECK(diningBalanceCents(q, entries, jan(4)) == 105000);
    CHECK(diningBalanceCents(q, entries, jan(5)) == 103750);  // 105000 - 1250
    CHECK(diningBalanceCents(q, entries, jan(6)) == 100750);  // 103750 - 3000
    CHECK(diningPace(q, entries, jan(6)).openingCents == 105000);
}

TEST_CASE("a balance update resets the balance and only later purchases subtract") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{buy(jan(5), 5000), setTo(jan(6), 90000), buy(jan(7), 1500)};
    CHECK(diningBalanceCents(q, entries, jan(5)) == 95000);  // 100000 - 5000
    CHECK(diningBalanceCents(q, entries, jan(6)) == 90000);  // reset to what was typed
    CHECK(diningBalanceCents(q, entries, jan(7)) == 88500);  // 90000 - 1500
}

TEST_CASE("entries apply by date, not by their place in the list") {
    const DiningQuarter q = quarter(100000);
    // The update is listed first but is dated after the purchase, which is already inside it.
    const Entries entries{setTo(jan(6), 90000), buy(jan(5), 5000)};
    CHECK(diningBalanceCents(q, entries, jan(6)) == 90000);
}

TEST_CASE("entries on the same day apply in list order") {
    const DiningQuarter q = quarter(100000);
    CHECK(diningBalanceCents(q, {setTo(jan(5), 80000), buy(jan(5), 2000)}, jan(5)) == 78000);  // 80000 - 2000
    CHECK(diningBalanceCents(q, {buy(jan(5), 2000), setTo(jan(5), 80000)}, jan(5)) == 80000);  // reset last
}

TEST_CASE("entries after today are not counted yet") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{buy(jan(5), 1000), buy(jan(9), 7000)};
    CHECK(diningPace(q, entries, jan(7)).balanceCents == 99000);  // only the Jan 5 purchase
}

TEST_CASE("a balance update lower than the logged balance counts the gap as unlogged") {
    const DiningQuarter q = quarter(100000);
    // Logged balance after the purchase is 100000 - 10000 = 90000.
    const Entries entries{buy(jan(5), 10000), setTo(jan(6), 85000), setTo(jan(7), 90000),
                          setTo(jan(8), 90000)};
    // Jan 6: 90000 - 85000 = 5000 unlogged. Jan 7: 90000 is above 85000, so 0. Jan 8: equal, 0.
    CHECK(diningUnloggedCents(q, entries) == Cents{0, 5000, 0, 0});
}

TEST_CASE("unlogged amounts stay at the index of their entry when the list is not in date order") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{setTo(jan(6), 85000), buy(jan(5), 10000)};  // 100000 - 10000 - 85000 = 5000
    CHECK(diningUnloggedCents(q, entries) == Cents{5000, 0});
}

TEST_CASE("Dining Plus entries never touch the Resident balance or its unlogged amounts") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{plusBuy(jan(5), 2000), plusSetTo(jan(5), 500), topUp(jan(5), 5000),
                          buy(jan(5), 1000)};
    CHECK(diningBalanceCents(q, entries, jan(5)) == 99000);  // 100000 - 1000, nothing else
    CHECK(diningUnloggedCents(q, entries) == Cents{0, 0, 0, 0});  // 500 is far below, yet not unlogged
    CHECK(diningPace(q, entries, jan(5)).balanceCents == 99000);
}

TEST_CASE("entries dated before the start or after the end are ignored") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{buy(jan(3), 5000), setTo(jan(3), 1000), buy(jan(14), 7000), buy(jan(5), 1000)};
    CHECK(diningBalanceCents(q, entries, jan(13)) == 99000);  // only the Jan 5 purchase counts
    CHECK(diningBalanceCents(q, entries, jan(20)) == 99000);  // still, a week after the end
}

// ---- Safe pace ---------------------------------------------------------------------------

TEST_CASE("the safe pace counts today and the last day and is rounded down to the cent") {
    const DiningQuarter q = quarter(100005);
    // Jan 5 to Jan 13 is 9 days: 100005 / 9 = 11111.67, down to 11111 (nearest would be 11112).
    const DiningPace pace = diningPace(q, {}, jan(5));
    CHECK(pace.daysLeft == 9);
    CHECK(pace.safePerDayCents == 11111);
    // Jan 4 is 10 days: 100005 / 10 = 10000.5, down to 10000.
    CHECK(diningPace(q, {}, jan(4)).safePerDayCents == 10000);
    // On the last day the whole balance is the safe pace.
    CHECK(diningPace(q, {}, jan(13)).safePerDayCents == 100005);
}

TEST_CASE("the safe pace leaves the set-aside points out, and never goes below zero") {
    // (100005 - 19999) = 80006 over 9 days = 8889.56, down to 8889.
    CHECK(diningPace(quarter(100005, 0, 19999), {}, jan(5)).safePerDayCents == 8889);
    // A balance of 200.00 under 300.00 set aside: nothing is safe to spend.
    CHECK(diningPace(quarter(100000, 0, 30000), {buy(jan(4), 80000)}, jan(5)).safePerDayCents == 0);
}

TEST_CASE("the safe pace is 0 once the quarter is over, with no days left") {
    const DiningPace pace = diningPace(quarter(100000), {buy(jan(5), 4000)}, jan(14));
    CHECK(pace.daysLeft == 0);
    CHECK(pace.safePerDayCents == 0);
}

// ---- Your pace, projection and when the points run out -----------------------------------

TEST_CASE("your pace and the projection stay hidden through day 3 and show on day 4") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{buy(jan(5), 4000)};
    for (int day : {4, 5, 6}) {  // days elapsed 1, 2, 3
        const DiningPace hidden = diningPace(q, entries, jan(day));
        CHECK(hidden.daysElapsed == day - 3);
        CHECK_FALSE(hidden.yourPerDayCents.has_value());
        CHECK_FALSE(hidden.projectedEndCents.has_value());
        CHECK_FALSE(hidden.runsOutOn.has_value());
    }
    // Jan 7 is day 4: used 4000 over 4 days = 1000 a day; 7 days left (Jan 7 to Jan 13).
    const DiningPace shown = diningPace(q, entries, jan(7));
    CHECK(shown.daysElapsed == 4);
    CHECK(shown.daysLeft == 7);
    REQUIRE(shown.yourPerDayCents.has_value());
    CHECK(*shown.yourPerDayCents == 1000);
    REQUIRE(shown.projectedEndCents.has_value());
    CHECK(*shown.projectedEndCents == 89000);  // 96000 - 4000 * 7 / 4
}

TEST_CASE("your pace and the projection round to the nearest cent, not down") {
    const DiningQuarter q = quarter(100000);
    // Used 1003, 4 days elapsed, 7 left. Pace 1003 / 4 = 250.75 -> 251.
    // Projection 98997 - 1003 * 7 / 4 = 98997 - 1755.25 = 97241.75 -> 97242.
    const DiningPace up = diningPace(q, {buy(jan(5), 1003)}, jan(7));
    CHECK(*up.yourPerDayCents == 251);
    CHECK(*up.projectedEndCents == 97242);
    // Used 1001: pace 250.25 -> 250. Projection 98999 - 1751.75 = 97247.25 -> 97247.
    const DiningPace down = diningPace(q, {buy(jan(5), 1001)}, jan(7));
    CHECK(*down.yourPerDayCents == 250);
    CHECK(*down.projectedEndCents == 97247);
}

TEST_CASE("the run-out day is today plus the whole days the balance lasts, only when on or before the end") {
    const DiningQuarter q = quarter(100000);
    // Jan 7, 4 days elapsed. Used 60000, balance 40000: 40000 * 4 / 60000 = 2.67, down to 2 -> Jan 9.
    CHECK(diningPace(q, {buy(jan(5), 60000)}, jan(7)).runsOutOn == jan(9));
    // Used 50000, balance 50000: 50000 * 4 / 50000 = 4 -> Jan 11.
    CHECK(diningPace(q, {buy(jan(5), 50000)}, jan(7)).runsOutOn == jan(11));
    // Used 40000, balance 60000: 6 days -> Jan 13, the last day itself. Round 2 rule change: this
    // used to be empty ("before the end"); now the run-out day exists when it is on or before the
    // end, exactly when the projection is below 0 (60000 - 40000 * 7 / 4 = -10000).
    CHECK(diningPace(q, {buy(jan(5), 40000)}, jan(7)).runsOutOn == jan(13));
    // Used 30000, balance 70000: 9.33 -> 9 days -> Jan 16, after the end.
    CHECK_FALSE(diningPace(q, {buy(jan(5), 30000)}, jan(7)).runsOutOn.has_value());
    // Day 3 is still in the warm-up, however fast the spending.
    CHECK_FALSE(diningPace(q, {buy(jan(5), 90000)}, jan(6)).runsOutOn.has_value());
}

TEST_CASE("running out exactly on the last day still gives a run-out day, and the status is Watch") {
    const DiningQuarter q = quarter(100000);  // Jan 4 to Jan 13; today Jan 7 is day 4 with 7 days left
    // Used 39000, balance 61000: floor(61000 * 4 / 39000) = floor(6.26) = 6 -> Jan 13, the end.
    // Projection 61000 - 39000 * 7 / 4 = 61000 - 68250 = -7250, below 0.
    const DiningPace onEnd = diningPace(q, {buy(jan(5), 39000)}, jan(7));
    CHECK(onEnd.balanceCents == 61000);
    CHECK(*onEnd.projectedEndCents == -7250);
    CHECK(onEnd.runsOutOn == jan(13));
    CHECK(onEnd.status == DiningStatus::Watch);  // 0 days early is not more than 3, and the balance is not below 0
    // Used 34000, balance 66000: floor(66000 * 4 / 34000) = floor(7.76) = 7 -> Jan 14, after the end.
    // Projection 66000 - 34000 * 7 / 4 = 66000 - 59500 = 6500, not below 0.
    const DiningPace pastEnd = diningPace(q, {buy(jan(5), 34000)}, jan(7));
    CHECK(*pastEnd.projectedEndCents == 6500);
    CHECK_FALSE(pastEnd.runsOutOn.has_value());
}

// ---- Status ------------------------------------------------------------------------------

TEST_CASE("running out exactly 3 days early is Watch and 4 days early is Over") {
    const DiningQuarter q = quarter(100000);
    // Used 55000, balance 45000: floor(45000 * 4 / 55000) = 3 -> Jan 10; 3 days before Jan 13.
    const DiningPace watch = diningPace(q, {buy(jan(5), 55000)}, jan(7));
    CHECK(watch.runsOutOn == jan(10));
    CHECK(watch.status == DiningStatus::Watch);
    // Used 60000, balance 40000: floor(2.67) = 2 -> Jan 9; 4 days before Jan 13.
    const DiningPace over = diningPace(q, {buy(jan(5), 60000)}, jan(7));
    CHECK(over.runsOutOn == jan(9));
    CHECK(over.status == DiningStatus::Over);
}

TEST_CASE("a balance below zero is Over even while your pace is still hidden") {
    // Jan 5 is day 2. 100000 - 110000 = -10000.
    const DiningPace pace = diningPace(quarter(100000), {buy(jan(4), 110000)}, jan(5));
    CHECK(pace.balanceCents == -10000);
    CHECK_FALSE(pace.yourPerDayCents.has_value());
    CHECK(pace.status == DiningStatus::Over);
    CHECK(pace.safePerDayCents == 0);
}

TEST_CASE("more than a week of SCU pace behind the line is Watch, exactly a week is On track") {
    // 700.00 over 70 days from start to end: SCU's line falls 10.00 a day, a week is 70.00 = 7000.
    // Jan 6 is day 3 (pace hidden): the line is 70000 * 68 / 70 = 68000, so the cutoff is 61000.
    const DiningQuarter q = longQuarter(70000);
    const DiningPace behind = diningPace(q, {buy(jan(4), 9001)}, jan(6));  // 60999, one cent under
    CHECK(behind.balanceCents == 60999);
    CHECK_FALSE(behind.runsOutOn.has_value());
    CHECK(behind.status == DiningStatus::Watch);
    // 61000 is exactly a week behind: not more than a week. A 6-day week (cutoff 62000) would
    // call this Watch, and an 8-day week (cutoff 60000) would call 60999 On track.
    CHECK(diningPace(q, {buy(jan(4), 9000)}, jan(6)).status == DiningStatus::OnTrack);
}

TEST_CASE("a quarter with no entries at all is On track with a flat projection") {
    const DiningPace pace = diningPace(quarter(100000), {}, jan(7));
    CHECK(pace.balanceCents == 100000);
    REQUIRE(pace.yourPerDayCents.has_value());
    CHECK(*pace.yourPerDayCents == 0);
    CHECK(*pace.projectedEndCents == 100000);
    CHECK_FALSE(pace.runsOutOn.has_value());
    CHECK(pace.status == DiningStatus::OnTrack);
    CHECK(pace.safePerDayCents == 14285);  // 100000 / 7 days left = 14285.7, down
    CHECK(pace.dailyBalanceCents == Cents{100000, 100000, 100000, 100000});
}

TEST_CASE("a student who only copies the balance still gets a pace and a chart") {
    // Opening 1000.00, wallet says 800.00 on Jan 5, no purchases logged at all.
    const DiningPace pace = diningPace(quarter(100000), {setTo(jan(5), 80000)}, jan(7));
    CHECK(pace.balanceCents == 80000);
    CHECK(*pace.yourPerDayCents == 5000);      // used 20000 over 4 days
    CHECK(*pace.projectedEndCents == 45000);   // 80000 - 20000 * 7 / 4
    CHECK(pace.dailyBalanceCents == Cents{100000, 80000, 80000, 80000});
}

TEST_CASE("a balance update far above the opening gives no negative pace and no division by zero") {
    // A typo: 26170.00 typed for 2617.00-ish points. used = 100000 - 2617000 < 0.
    const DiningPace pace = diningPace(quarter(100000), {setTo(jan(5), 2617000)}, jan(7));
    CHECK(pace.balanceCents == 2617000);
    REQUIRE(pace.yourPerDayCents.has_value());
    CHECK(*pace.yourPerDayCents == 0);
    CHECK(*pace.projectedEndCents == 2617000);  // the projection is the balance itself
    CHECK_FALSE(pace.runsOutOn.has_value());
    CHECK(pace.status == DiningStatus::OnTrack);
    CHECK(pace.safePerDayCents == 373857);  // 2617000 / 7 = 373857.14, down
    CHECK(diningUnloggedCents(quarter(100000), {setTo(jan(5), 2617000)}) == Cents{0});
}

// ---- The SCU line and boundary dates ------------------------------------------------------

TEST_CASE("the SCU line falls straight from the opening to 0, rounded down") {
    const DiningQuarter q = longQuarter(70000);  // 70 days from start to end: 1000 a day
    CHECK(diningPace(q, {}, QDate(2027, 1, 1)).scuLineCents == 70000);  // before the start
    CHECK(diningPace(q, {}, jan(4)).scuLineCents == 70000);
    CHECK(diningPace(q, {}, jan(6)).scuLineCents == 68000);   // 68 days to Mar 15
    CHECK(diningPace(q, {}, QDate(2027, 3, 15)).scuLineCents == 0);
    CHECK(diningPace(q, {}, QDate(2027, 3, 16)).scuLineCents == 0);
    // 70001 * 68 / 70 = 68000.97, down to 68000.
    CHECK(diningPace(longQuarter(70001), {}, jan(6)).scuLineCents == 68000);
}

TEST_CASE("before the start the whole quarter is ahead and nothing is graded") {
    const QDate beforeStart = jan(3);
    const DiningPace pace = diningPace(quarter(100000), {buy(jan(2), 5000)}, beforeStart);
    CHECK(pace.quarterDays == 10);
    CHECK(pace.daysElapsed == 0);
    CHECK(pace.daysLeft == 10);
    CHECK(pace.balanceCents == 100000);  // the Jan 2 purchase is before the start
    CHECK(pace.safePerDayCents == 10000);
    CHECK(pace.scuLineCents == 100000);
    CHECK_FALSE(pace.yourPerDayCents.has_value());
    CHECK(pace.status == DiningStatus::OnTrack);
    CHECK(pace.dailyBalanceCents.isEmpty());
}

TEST_CASE("on the first day the safe pace spreads over the whole quarter") {
    const DiningPace pace = diningPace(quarter(100000), {buy(jan(4), 2500)}, jan(4));
    CHECK(pace.daysElapsed == 1);
    CHECK(pace.daysLeft == 10);
    CHECK(pace.safePerDayCents == 9750);  // 97500 / 10
    CHECK(pace.scuLineCents == 100000);
    CHECK_FALSE(pace.yourPerDayCents.has_value());
    CHECK(pace.status == DiningStatus::OnTrack);
    CHECK(pace.dailyBalanceCents == Cents{97500});
}

TEST_CASE("on the last day one day is left and the whole balance is safe to spend") {
    const DiningPace pace = diningPace(quarter(100000), {buy(jan(5), 4000)}, jan(13));
    CHECK(pace.daysElapsed == 10);
    CHECK(pace.daysLeft == 1);
    CHECK(pace.safePerDayCents == 96000);
    CHECK(*pace.yourPerDayCents == 400);       // 4000 / 10
    CHECK(*pace.projectedEndCents == 95600);   // 96000 - 4000 * 1 / 10
    CHECK_FALSE(pace.runsOutOn.has_value());
    CHECK(pace.scuLineCents == 0);
    CHECK(pace.status == DiningStatus::OnTrack);
    CHECK(pace.dailyBalanceCents.size() == 10);
}

TEST_CASE("the day after the end has nothing left to pace; only a negative balance is Over") {
    const DiningQuarter q = quarter(100000);
    // The Jan 14 purchase is after the end and ignored: 100000 - 4000 = 96000.
    const DiningPace done = diningPace(q, {buy(jan(5), 4000), buy(jan(14), 9999)}, jan(14));
    CHECK(done.balanceCents == 96000);
    CHECK(done.daysElapsed == 10);
    CHECK(done.daysLeft == 0);
    CHECK(done.safePerDayCents == 0);
    CHECK_FALSE(done.runsOutOn.has_value());
    CHECK(done.status == DiningStatus::OnTrack);
    CHECK(done.dailyBalanceCents.size() == 10);
    // 100000 - 105000 = -5000.
    const DiningPace broke = diningPace(q, {buy(jan(5), 105000)}, jan(14));
    CHECK(broke.balanceCents == -5000);
    CHECK(broke.status == DiningStatus::Over);
}

TEST_CASE("a one-day quarter works without dividing by zero") {
    DiningQuarter q = quarter(50000);
    q.end = q.start;  // Jan 4 only
    const DiningPace today = diningPace(q, {}, jan(4));
    CHECK(today.quarterDays == 1);
    CHECK(today.daysElapsed == 1);
    CHECK(today.daysLeft == 1);
    CHECK(today.safePerDayCents == 50000);
    CHECK(today.scuLineCents == 0);
    CHECK_FALSE(today.yourPerDayCents.has_value());
    CHECK(today.status == DiningStatus::OnTrack);
    CHECK(diningPace(q, {}, jan(3)).scuLineCents == 50000);  // before: the opening
    CHECK(diningPace(q, {}, jan(5)).daysLeft == 0);
    // Spending the whole opening leaves 0, which is not behind a line of 0 minus a week of 50000.
    CHECK(diningPace(q, {buy(jan(4), 50000)}, jan(4)).status == DiningStatus::OnTrack);
}

// ---- Points lost -------------------------------------------------------------------------

TEST_CASE("Fall and Winter lose the projection beyond the 100 that carry; Spring and Custom lose all of it") {
    // Jan 7 with 4000 used: projection 96000 - 4000 * 7 / 4 = 89000.
    const Entries entries{buy(jan(5), 4000)};
    const DiningPace fallPace = diningPace(quarter(100000, 0, 0, "Fall 2026"), entries, jan(7));
    CHECK(fallPace.carriesOver);
    CHECK(fallPace.pointsLostCents == 79000);  // 89000 - 10000
    CHECK(diningPace(quarter(100000, 0, 0, "Winter 2027"), entries, jan(7)).pointsLostCents == 79000);
    const DiningPace springPace = diningPace(quarter(100000, 0, 0, "Spring 2027"), entries, jan(7));
    CHECK_FALSE(springPace.carriesOver);
    CHECK(springPace.pointsLostCents == 89000);
    // A Custom quarter named "Fall 2026" uses the Spring rule.
    const DiningPace custom = diningPace(quarter(100000, 0, 0, "Fall 2026", "Custom"), entries, jan(7));
    CHECK_FALSE(custom.carriesOver);
    CHECK(custom.pointsLostCents == 89000);
}

TEST_CASE("points lost never go below zero, and are 0 without a projection") {
    // Used 34548, balance 65452, projection 65452 - 34548 * 7 / 4 = 65452 - 60459 = 4993.
    const Entries slow{buy(jan(5), 34548)};
    CHECK(diningPace(quarter(100000, 0, 0, "Fall 2026"), slow, jan(7)).pointsLostCents == 0);   // under the 100
    CHECK(diningPace(quarter(100000, 0, 0, "Spring 2027"), slow, jan(7)).pointsLostCents == 4993);
    // Used 60000: projection 40000 - 105000 is negative, so nothing is lost either way.
    const Entries fast{buy(jan(5), 60000)};
    CHECK(diningPace(quarter(100000, 0, 0, "Spring 2027"), fast, jan(7)).pointsLostCents == 0);
    CHECK(diningPace(quarter(100000, 0, 0, "Fall 2026"), fast, jan(7)).pointsLostCents == 0);
    // Day 3: no projection yet.
    CHECK(diningPace(quarter(100000, 0, 0, "Spring 2027"), slow, jan(6)).pointsLostCents == 0);
}

TEST_CASE("after the end the points lost come from the final balance") {
    // 100000 - 75000 = 25000 left on Jan 14.
    const Entries entries{buy(jan(5), 75000)};
    CHECK(diningPace(quarter(100000, 0, 0, "Fall 2026"), entries, jan(14)).pointsLostCents == 15000);  // 25000 - 10000
    CHECK(diningPace(quarter(100000, 0, 0, "Spring 2027"), entries, jan(14)).pointsLostCents == 25000);
    CHECK(diningPace(quarter(100000, 0, 0, "Fall 2026"), {buy(jan(5), 92000)}, jan(14)).pointsLostCents == 0);  // 8000 left
}

TEST_CASE("only a Fall or Winter quarter that is not Custom carries points over") {
    CHECK(diningQuarterCarriesOver(quarter(1, 0, 0, "Fall 2026")));
    CHECK(diningQuarterCarriesOver(quarter(1, 0, 0, "Winter 2027")));
    CHECK(diningQuarterCarriesOver(quarter(1, 0, 0, "fall 2026")));
    CHECK_FALSE(diningQuarterCarriesOver(quarter(1, 0, 0, "Spring 2027")));
    CHECK_FALSE(diningQuarterCarriesOver(quarter(1, 0, 0, "Winter 2027", "Custom")));
    CHECK_FALSE(diningQuarterCarriesOver(quarter(1, 0, 0, "Summer")));
}

TEST_CASE("Grad carries over like the undergrad plans and Law carries only from a Fall semester") {
    // The term the points roll into, or an empty string when every point left is lost.
    const auto into = [](const QString &name, const QString &plan) {
        return diningCarryOverInto(quarter(1, 0, 0, name, plan)).value_or(QString());
    };
    const auto carries = [](const QString &name, const QString &plan) {
        return diningQuarterCarriesOver(quarter(1, 0, 0, name, plan));
    };
    // Grad follows the undergrad quarters: Fall into Winter, Winter into Spring, Spring loses all.
    CHECK(diningCarryOverInto(quarter(1, 0, 0, "Fall 2026", "Grad")).has_value());
    CHECK(into("Fall 2026", "Grad") == "Winter");
    CHECK(carries("Fall 2026", "Grad"));
    CHECK(into("Winter 2027", "Grad") == "Spring");
    CHECK(carries("Winter 2027", "Grad"));
    CHECK_FALSE(diningCarryOverInto(quarter(1, 0, 0, "Spring 2027", "Grad")).has_value());
    CHECK_FALSE(carries("Spring 2027", "Grad"));
    // Law carries only from its Fall semester, into the Spring semester; the name matches in any case.
    CHECK(into("Fall 2026 semester", "Law") == "Spring");
    CHECK(carries("Fall 2026 semester", "Law"));
    CHECK(into("fall 2026 semester", "Law") == "Spring");
    CHECK(carries("fall 2026 semester", "Law"));
    CHECK_FALSE(diningCarryOverInto(quarter(1, 0, 0, "Spring 2027 semester", "Law")).has_value());
    CHECK_FALSE(carries("Spring 2027 semester", "Law"));
    CHECK_FALSE(diningCarryOverInto(quarter(1, 0, 0, "Winter 2027", "Law")).has_value());
    CHECK_FALSE(carries("Winter 2027", "Law"));
    // Custom loses every point, whatever it is named.
    CHECK_FALSE(diningCarryOverInto(quarter(1, 0, 0, "Fall 2026 semester", "Custom")).has_value());
    CHECK_FALSE(carries("Fall 2026 semester", "Custom"));
    CHECK_FALSE(diningCarryOverInto(quarter(1, 0, 0, "Fall 2026", "Custom")).has_value());
    CHECK_FALSE(carries("Fall 2026", "Custom"));
    // The undergrad plans are as they were.
    CHECK(into("Fall 2026", "Apartment") == "Winter");
    CHECK(carries("Fall 2026", "Apartment"));
    CHECK(into("Winter 2027", "Preferred") == "Spring");
    CHECK(carries("Winter 2027", "Preferred"));
}

namespace {
// A term of any plan between two dates (the helpers above only build Jan 4 to Jan 13 and Fall).
DiningQuarter termOf(const QString &name, const QString &plan, const QDate &start, const QDate &end,
                     qint64 starting) {
    DiningQuarter q = quarter(starting, 0, 0, name, plan);
    q.start = start;
    q.end = end;
    return q;
}
// Grad Fall 2026: Sep 21 to Dec 11 (82 days), 336.00 points.
DiningQuarter gradFall() { return fall(33600, "Grad"); }
// Grad Spring 2027: Mar 30 to Jun 10 (73 days), 336.00 points.
DiningQuarter gradSpring() {
    return termOf("Spring 2027", "Grad", QDate(2027, 3, 30), QDate(2027, 6, 10), 33600);
}
// Law Fall semester: Aug 17 to Dec 18 2026 (124 days, 123 from start to end), 504.00 points.
DiningQuarter lawFall() {
    return termOf("Fall 2026 semester", "Law", QDate(2026, 8, 17), QDate(2026, 12, 18), 50400);
}
// Law Spring semester: Jan 11 to May 19 2027 (129 days, 128 from start to end), 504.00 points.
DiningQuarter lawSpring() {
    return termOf("Spring 2027 semester", "Law", QDate(2027, 1, 11), QDate(2027, 5, 19), 50400);
}
}  // namespace

TEST_CASE("a Grad Fall quarter carries up to 100 points into Winter") {
    // Winter starts Jan 4 2027, 24 days after Dec 11. Final balance = 33600 - the Dec 1 purchase.
    const QDate newStart(2027, 1, 4);
    const auto carry = [&](qint64 purchase) {
        return diningCarryOverCents(gradFall(), {buy(QDate(2026, 12, 1), purchase)}, newStart);
    };
    REQUIRE(carry(13600).has_value());
    CHECK(*carry(13600) == 10000);  // 33600 - 13600 = 20000 left, capped at 100.00
    CHECK(*carry(23600) == 10000);  // exactly 100.00 left
    REQUIRE(carry(23601).has_value());
    CHECK(*carry(23601) == 9999);   // 99.99 left carries as it is
    CHECK(*carry(30000) == 3600);   // 36.00 left carries as it is
    REQUIRE(carry(40000).has_value());
    CHECK(*carry(40000) == 0);      // 33600 - 40000 = -6400 carries 0, not nothing

    // Today Dec 3 is day 74 with 9 days left. 10000 bought on Oct 1: balance 23600; projection
    // (23600 * 74 - 10000 * 9) / 74 = 1656400 / 74 = 22383.78 -> 22384; lost 22384 - 10000 = 12384.
    const DiningPace live = diningPace(gradFall(), {buy(QDate(2026, 10, 1), 10000)}, QDate(2026, 12, 3));
    CHECK(live.carriesOver);
    REQUIRE(live.projectedEndCents.has_value());
    CHECK(*live.projectedEndCents == 22384);
    CHECK(live.pointsLostCents == 12384);

    // After the end the final balance is used: 33600 - 10000 = 23600 on Dec 14, so 13600 is lost;
    // a final balance under the 100 loses nothing (33600 - 24000 = 9600).
    const DiningPace ended = diningPace(gradFall(), {buy(QDate(2026, 10, 1), 10000)}, QDate(2026, 12, 14));
    CHECK(ended.carriesOver);
    CHECK(ended.pointsLostCents == 13600);
    CHECK(diningPace(gradFall(), {buy(QDate(2026, 10, 1), 24000)}, QDate(2026, 12, 14)).pointsLostCents == 0);
}

TEST_CASE("a Grad Spring quarter loses every point left") {
    const QDate later = gradSpring().end.addDays(10);  // Jun 20
    CHECK_FALSE(diningCarryOverCents(gradSpring(), {}, later).has_value());
    CHECK_FALSE(diningCarryOverCents(gradSpring(), {buy(QDate(2027, 4, 15), 18600)}, later).has_value());

    // May 30 is day 62 with 12 days left. 18600 bought on Apr 15: balance 15000; projection
    // (15000 * 62 - 18600 * 12) / 62 = 706800 / 62 = 11400, and all of it is lost.
    const DiningPace live = diningPace(gradSpring(), {buy(QDate(2027, 4, 15), 18600)}, QDate(2027, 5, 30));
    CHECK_FALSE(live.carriesOver);
    REQUIRE(live.projectedEndCents.has_value());
    CHECK(*live.projectedEndCents == 11400);
    CHECK(live.pointsLostCents == 11400);

    // After the end: 33600 - 10000 = 23600 on Jun 15, all of it lost.
    const DiningPace ended = diningPace(gradSpring(), {buy(QDate(2027, 4, 15), 10000)}, QDate(2027, 6, 15));
    CHECK_FALSE(ended.carriesOver);
    CHECK(ended.pointsLostCents == 23600);
}

TEST_CASE("a Law Fall semester carries up to 100 points into the Spring semester") {
    // The Spring semester starts Jan 11 2027, 24 days after Dec 18. Final balance = 50400 - the Dec 1 purchase.
    const QDate newStart(2027, 1, 11);
    const auto carry = [&](qint64 purchase, const QDate &start) {
        return diningCarryOverCents(lawFall(), {buy(QDate(2026, 12, 1), purchase)}, start);
    };
    REQUIRE(carry(30400, newStart).has_value());
    CHECK(*carry(30400, newStart) == 10000);  // 50400 - 30400 = 20000 left, capped at 100.00
    CHECK(*carry(40400, newStart) == 10000);  // exactly 100.00 left
    REQUIRE(carry(40401, newStart).has_value());
    CHECK(*carry(40401, newStart) == 9999);   // 99.99 left carries as it is
    CHECK(*carry(46150, newStart) == 4250);   // 42.50 left carries as it is
    REQUIRE(carry(60000, newStart).has_value());
    CHECK(*carry(60000, newStart) == 0);      // 50400 - 60000 = -9600 carries 0, not nothing

    // The 30-day window counts from Dec 18: Jan 17 is 30 days, Jan 18 is 31.
    CHECK(carry(30400, QDate(2027, 1, 17)).has_value());
    CHECK(*carry(30400, QDate(2027, 1, 17)) == 10000);
    CHECK_FALSE(carry(30400, QDate(2027, 1, 18)).has_value());
    CHECK_FALSE(carry(30400, QDate(2026, 12, 18)).has_value());  // the day it ends

    // Dec 1 is day 107 with 18 days left. 10700 bought on Oct 1 is 100 a day: balance 39700;
    // projection (39700 * 107 - 10700 * 18) / 107 = 39700 - 1800 = 37900; lost 37900 - 10000 = 27900.
    const DiningPace live = diningPace(lawFall(), {buy(QDate(2026, 10, 1), 10700)}, QDate(2026, 12, 1));
    CHECK(live.carriesOver);
    REQUIRE(live.projectedEndCents.has_value());
    CHECK(*live.projectedEndCents == 37900);
    CHECK(live.pointsLostCents == 27900);

    // After the end: 50400 - 30400 = 20000 on Dec 20, so 10000 is lost.
    const DiningPace ended = diningPace(lawFall(), {buy(QDate(2026, 10, 1), 30400)}, QDate(2026, 12, 20));
    CHECK(ended.carriesOver);
    CHECK(ended.pointsLostCents == 10000);
}

TEST_CASE("a Law Spring semester loses every point left") {
    CHECK_FALSE(diningCarryOverCents(lawSpring(), {}, QDate(2027, 6, 1)).has_value());  // 13 days after May 19
    CHECK_FALSE(diningCarryOverCents(lawSpring(), {buy(QDate(2027, 2, 1), 10000)}, QDate(2027, 5, 25)).has_value());

    // Apr 20 is day 100 with 30 days left. 10000 bought on Feb 1 is 100 a day: balance 40400;
    // projection (40400 * 100 - 10000 * 30) / 100 = 40400 - 3000 = 37400, and all of it is lost.
    const DiningPace live = diningPace(lawSpring(), {buy(QDate(2027, 2, 1), 10000)}, QDate(2027, 4, 20));
    CHECK_FALSE(live.carriesOver);
    REQUIRE(live.projectedEndCents.has_value());
    CHECK(*live.projectedEndCents == 37400);
    CHECK(live.pointsLostCents == 37400);

    // After the end: 50400 - 10000 = 40400 on May 25, all of it lost.
    const DiningPace ended = diningPace(lawSpring(), {buy(QDate(2027, 2, 1), 10000)}, QDate(2027, 5, 25));
    CHECK_FALSE(ended.carriesOver);
    CHECK(ended.pointsLostCents == 40400);
}

// ---- Carry-over into the next quarter ----------------------------------------------------

TEST_CASE("carry-over is capped at 100 points") {
    const QDate newStart(2027, 1, 4);
    // Plan 2617.00 = 261700. Final balance after one Dec 1 purchase, in cents.
    const auto carry = [&](qint64 purchase) { return diningCarryOverCents(fall(), {buy(QDate(2026, 12, 1), purchase)}, newStart); };
    REQUIRE(carry(251699).has_value());
    CHECK(*carry(251699) == 10000);  // 100.01 points left carries 100.00
    CHECK(*carry(251700) == 10000);  // exactly 100.00
    CHECK(*carry(251701) == 9999);   // 99.99 carries as it is
    CHECK(*carry(251600) == 10000);  // 101.00 points left carries exactly 100
}

TEST_CASE("a negative final balance carries 0, not nothing") {
    // 261700 - 270000 = -8300.
    const auto carried = diningCarryOverCents(fall(), {buy(QDate(2026, 12, 1), 270000)}, QDate(2027, 1, 4));
    REQUIRE(carried.has_value());
    CHECK(*carried == 0);
}

TEST_CASE("carry-over only fills in within 30 days of the old quarter's end") {
    const QDate end(2026, 12, 11);
    const auto carryOn = [&](int daysAfterEnd) { return diningCarryOverCents(fall(), {}, end.addDays(daysAfterEnd)); };
    CHECK(carryOn(1).has_value());    // Dec 12
    CHECK(carryOn(30).has_value());   // Jan 10, the last day inside the window
    CHECK_FALSE(carryOn(31).has_value());  // Jan 11
    CHECK_FALSE(carryOn(0).has_value());   // the same day the old quarter ends
    CHECK_FALSE(carryOn(-5).has_value());  // overlapping the old quarter
    CHECK(*carryOn(30) == 10000);
}

TEST_CASE("Spring and Custom quarters carry nothing into the next one") {
    DiningQuarter spring = quarter(261700, 0, 0, "Spring 2027");
    spring.start = QDate(2027, 3, 30);
    spring.end = QDate(2027, 6, 10);
    CHECK_FALSE(diningCarryOverCents(spring, {}, QDate(2027, 6, 20)).has_value());
    CHECK_FALSE(diningCarryOverCents(fall(261700, "Custom"), {}, QDate(2027, 1, 4)).has_value());
    // A Winter quarter does carry into the one that follows it.
    DiningQuarter winter = quarter(261700);
    winter.end = QDate(2027, 3, 19);
    const auto carried = diningCarryOverCents(winter, {}, QDate(2027, 3, 30));  // 11 days later
    REQUIRE(carried.has_value());
    CHECK(*carried == 10000);
}

TEST_CASE("carry-over uses the old quarter's balance at its end, from Resident entries only") {
    const QDate newStart(2027, 1, 4);
    // 261700 - 256700 = 5000; the Dec 12 purchase is after the end; Dining Plus is separate.
    const Entries entries{buy(QDate(2026, 12, 1), 256700), plusBuy(QDate(2026, 12, 2), 3000),
                          buy(QDate(2026, 12, 12), 1000)};
    CHECK(*diningCarryOverCents(fall(), entries, newStart) == 5000);
    // A balance update at the end resets it to what the wallet said.
    Entries withUpdate = entries;
    withUpdate.append(setTo(QDate(2026, 12, 10), 4321));
    CHECK(*diningCarryOverCents(fall(), withUpdate, newStart) == 4321);
}

// ---- The chart's daily balance and Dining Plus -------------------------------------------

TEST_CASE("the daily balance has the end-of-day balance for each day from the start to today") {
    const DiningQuarter q = quarter(100000);
    const Entries entries{buy(jan(5), 1000), buy(jan(5), 500), setTo(jan(6), 96000),
                          buy(jan(7), 2000), plusBuy(jan(5), 9999)};
    // Jan 4: 100000. Jan 5: 100000 - 1000 - 500 = 98500. Jan 6: reset to 96000. Jan 7: 96000 - 2000 = 94000.
    const DiningPace pace = diningPace(q, entries, jan(7));
    CHECK(pace.dailyBalanceCents == Cents{100000, 98500, 96000, 94000});
    CHECK(pace.dailyBalanceCents.last() == pace.balanceCents);
}

TEST_CASE("the daily balance stops at the end of the quarter and is empty before it starts") {
    const DiningQuarter q = quarter(100000);
    CHECK(diningPace(q, {}, jan(3)).dailyBalanceCents.isEmpty());
    CHECK(diningPace(q, {}, jan(4)).dailyBalanceCents.size() == 1);
    CHECK(diningPace(q, {}, jan(13)).dailyBalanceCents.size() == 10);
    const Cents afterEnd = diningPace(q, {buy(jan(13), 1000)}, jan(20)).dailyBalanceCents;
    CHECK(afterEnd.size() == 10);
    CHECK(afterEnd.first() == 100000);
    CHECK(afterEnd.last() == 99000);  // the Jan 13 purchase lands on the last day
}

TEST_CASE("Dining Plus is top-ups minus its purchases, and a Dining Plus update resets it") {
    const Entries entries{topUp(jan(5), 5000), plusBuy(jan(6), 1200), buy(jan(6), 999),
                          topUp(jan(8), 2000), setTo(jan(8), 1), plusSetTo(jan(9), 3000),
                          plusBuy(jan(10), 500)};
    CHECK(diningPlusBalanceCents(entries, jan(4)) == 0);
    CHECK(diningPlusBalanceCents(entries, jan(5)) == 5000);
    CHECK(diningPlusBalanceCents(entries, jan(6)) == 3800);   // 5000 - 1200; the Resident purchase is not here
    CHECK(diningPlusBalanceCents(entries, jan(8)) == 5800);   // 3800 + 2000
    CHECK(diningPlusBalanceCents(entries, jan(9)) == 3000);   // reset to what the wallet said
    CHECK(diningPlusBalanceCents(entries, jan(10)) == 2500);  // 3000 - 500
    CHECK(diningPlusBalanceCents(entries, QDate(2027, 6, 1)) == 2500);  // it never expires
}
