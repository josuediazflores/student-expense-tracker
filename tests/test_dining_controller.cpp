// Dining points through the Controller: diningScreen(today), the Home card, the setup form,
// the save and log calls, the Dining Plus top-up that also writes an expense, and the linked
// delete. Built from docs/plans/dining-points.md "Lane build spec". Every case passes a fixed
// `today`. Dates: 2027-01-04 (start of Winter) is a Monday, so 2027-02-02 is a Tuesday and
// 2026-12-03 a Thursday. Expected numbers are worked out by hand in the comment on each case.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DiningPoints.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QVector>

#include <memory>
#include <optional>
#include <vector>

using namespace persistence_test;

namespace {
const QString kDot = QString::fromUtf8(" \xC2\xB7 ");
const QDate kFeb2(2027, 2, 2);
const QDate kDec3(2026, 12, 3);

QDate d(int year, int month, int day) { return QDate(year, month, day); }

// The fake display that also records askLinkedDelete.
struct LinkedFake : FakeDisplay {
    void askLinkedDelete(const LinkedDeletePrompt &p) override {
        linked.push_back(p);
        events.push_back('L');
    }
    std::vector<LinkedDeletePrompt> linked;
};

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    LinkedFake display;
    Wired() { controller.setDisplay(&display); }
    QString lastMessage() const { return display.messages.empty() ? QString() : display.messages.back().first; }
    bool lastWasError() const { return !display.messages.empty() && display.messages.back().second; }
    void clear() {
        display.screens.clear();
        display.messages.clear();
        display.deletions.clear();
        display.linked.clear();
        display.events.clear();
    }
};

// The same, saving to a real file (declaration order: the file, then the store that uses it).
struct Stored {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store = std::make_unique<BudgetStore>(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    LinkedFake display;
    Stored() {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }
    // Ends this fixture's hold on the file (the store's single-instance lock) so reopen() can load it.
    void closeStore() {
        controller.setStore(nullptr);
        store.reset();
    }
    // Takes the file again after closeStore(), so the test can keep saving.
    void openStore() {
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        REQUIRE(controller.loadSaved());  // a store saves only after it has loaded the file
    }
};

DiningQuarter makeQuarter(const QString &name, const QDate &start, const QDate &end, qint64 starting,
                          const QString &plan, qint64 carried = 0, qint64 setAside = 0) {
    DiningQuarter q;
    q.name = name;
    q.plan = plan;
    q.start = start;
    q.end = end;
    q.startingCents = starting;
    q.carriedCents = carried;
    q.setAsideCents = setAside;
    return q;
}
// Fall is 82 days, Winter 75 and Spring 73, both ends counted.
DiningQuarter fall(const QString &plan = "Preferred", qint64 starting = 261700) {
    return makeQuarter("Fall 2026", d(2026, 9, 21), d(2026, 12, 11), starting, plan);
}
DiningQuarter winter(qint64 carried = 0, qint64 setAside = 0, const QString &plan = "Preferred",
                     qint64 starting = 261700) {
    return makeQuarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), starting, plan, carried, setAside);
}
DiningQuarter spring() { return makeQuarter("Spring 2027", d(2027, 3, 30), d(2027, 6, 10), 33600, "Apartment"); }

void addQuarter(BudgetModel &model, const DiningQuarter &q) {
    QString error;
    REQUIRE_MESSAGE(model.addDiningQuarter(q, &error), error.toStdString());
}

void addEntry(BudgetModel &model, DiningWallet wallet, DiningEntryKind kind, const QDate &date,
              qint64 cents, const QString &place = QString()) {
    DiningEntry e;
    e.wallet = wallet;
    e.kind = kind;
    e.date = date;
    e.cents = cents;
    e.place = place;
    QString error;
    REQUIRE_MESSAGE(model.addDiningEntry(e, &error), error.toStdString());
}

// A points purchase is an expense in Dining points paid with Dining points or Dining Plus (docs/plans/dining-log.md).
void addPrepaid(BudgetModel &model, ExpensePayment paidWith, const QDate &date, qint64 cents,
                const QString &place) {
    QString error;
    const QString amount = QString("%1.%2").arg(cents / 100).arg(cents % 100, 2, 10, QChar('0'));
    REQUIRE_MESSAGE(model.addExpense(amount, date, "Dining points", {}, place, QString(), &error), error.toStdString());
    REQUIRE_MESSAGE(model.setExpensePayment(model.expenses().size() - 1, paidWith, &error), error.toStdString());
}

void addPurchase(BudgetModel &model, const QDate &date, qint64 cents, const QString &place = QString()) {
    addPrepaid(model, ExpensePayment::DiningPoints, date, cents, place);
}

void addPlusPurchase(BudgetModel &model, const QDate &date, qint64 cents, const QString &place = QString()) {
    addPrepaid(model, ExpensePayment::DiningPlus, date, cents, place);
}

// A balance update is an adjustment: a signed change saved on top of the logged expenses.
void addAdjustment(BudgetModel &model, DiningWallet wallet, const QDate &date, qint64 changeCents) {
    addEntry(model, wallet, DiningEntryKind::Adjustment, date, changeCents);
}

// Winter with 900.00 used by Feb 2: 300.00 on Jan 10 and 600.00 on Jan 20.
void midWinter(BudgetModel &model, const DiningQuarter &q = winter()) {
    addQuarter(model, q);
    addPurchase(model, d(2027, 1, 10), 30000, "Benson");
    addPurchase(model, d(2027, 1, 20), 60000);
}

// Fall, Preferred (2617.00), with 2,200.00 used by Dec 3: 2,000.00 on Oct 1 and 200.00 on Dec 1.
void lateFall(BudgetModel &model, const QString &plan = "Preferred") {
    addQuarter(model, fall(plan));
    addPurchase(model, d(2026, 10, 1), 200000);
    addPurchase(model, d(2026, 12, 1), 20000);
}

// Winter with `first` + `second` used before Feb 2, as two purchases.
void winterUsing(BudgetModel &model, qint64 first, qint64 second) {
    addQuarter(model, winter());
    addPurchase(model, d(2027, 1, 10), first);
    addPurchase(model, d(2027, 1, 20), second);
}

DiningScreen screenOf(BudgetModel &model, const QDate &today) {
    BudgetController controller(model);
    return controller.diningScreen(today);
}

HomeScreen homeOf(BudgetModel &model, const QDate &today) {
    BudgetController controller(model);
    return controller.homeScreen(today);
}

void addTopUpExpense(BudgetModel &model, const QString &amount, const QDate &date, const QString &note = QString(),
                     const QString &category = "Dining points", const QString &name = "Dining Plus") {
    QString error;
    REQUIRE_MESSAGE(model.addExpense(amount, date, category, {}, name, note, &error), error.toStdString());
}

const QString kLinkedEntryMessage = QStringLiteral(
    "This top-up also saved a 25.00 Dining Plus expense in Dining points. Delete that expense too?");
const QString kLinkedExpenseMessage = QStringLiteral(
    "This expense added 25.00 to Dining Plus. Take it off your Dining Plus balance too?");
}  // namespace

// ---- The Dining screen ----------------------------------------------------------------

TEST_CASE("diningScreen mid-quarter spells out every line") {
    // Winter: 75 days. Feb 2 is day 30 (elapsed 30, left 46). Used 900.00, so balance 1,717.00.
    // Safe: 171700 / 46 = 3732.6 -> 37.32 a day, x7 = 261.24. Your pace: 90000 / 30 = 30.00.
    // Projection: 171700 - 90000 * 46 / 30 = 33700 -> 337 points. Runs out on day 57: after the end.
    // SCU line: 261700 * 45 / 74 = 159141, a week is 24755, so 1,717.00 is not behind it: On track.
    // Losing: 337.00 - 100 = 237 points, but the heads-up waits for the last 21 days.
    Wired w;
    midWinter(w.model);
    const DiningScreen s = screenOf(w.model, kFeb2);

    CHECK(s.hasQuarter);
    CHECK(s.title == "Winter 2027" + kDot + "Preferred");
    CHECK(s.pointsHeading == "Points left" + kHeadingSeparator + "Tue, Feb 2");
    CHECK(s.pointsLeft == "1,717.00");
    CHECK_FALSE(s.negative);
    CHECK(s.status == BudgetStatus::OnTrack);
    CHECK(s.statusText == "On track");
    CHECK(s.safePace == "That's 37.32 a day, or 261.24 a week, until finals end Mar 19.");
    CHECK(s.setAside.isEmpty());
    CHECK(s.yourPace == "You're using 30.00 a day");
    CHECK(s.projection == "At this pace you'll end with 337 points");
    CHECK(s.headsUp.isEmpty());
    CHECK(s.diningPlus == "0.00");
    CHECK(s.nextQuarter.isEmpty());
}

TEST_CASE("points kept for later show a line and come off the safe pace, not the projection") {
    // Same quarter with 150.00 set aside: (171700 - 15000) / 46 = 3406.5 -> 34.06 a day, x7 = 238.42.
    Wired w;
    midWinter(w.model, winter(0, 15000));
    const DiningScreen s = screenOf(w.model, kFeb2);

    CHECK(s.setAside == "150.00 kept for later");
    CHECK(s.pointsLeft == "1,717.00");
    CHECK(s.safePace == "That's 34.06 a day, or 238.42 a week, until finals end Mar 19.");
    CHECK(s.projection == "At this pace you'll end with 337 points");
}

TEST_CASE("your pace is hidden through day 3 and shows on day 4") {
    // 100.00 spent on Jan 5. Jan 6 is day 3: hidden. Jan 7 is day 4: 10000 / 4 = 25.00 a day,
    // 72 days left (Jan 7..Mar 19), projection 251700 - 10000 * 72 / 4 = 71700 -> 717 points.
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 1, 5), 10000);

    const DiningScreen day3 = screenOf(w.model, d(2027, 1, 6));
    CHECK(day3.yourPace == "Your pace shows after 3 days.");
    CHECK(day3.projection.isEmpty());
    CHECK(day3.headsUp.isEmpty());

    const DiningScreen day4 = screenOf(w.model, d(2027, 1, 7));
    CHECK(day4.yourPace == "You're using 25.00 a day");
    CHECK(day4.projection == "At this pace you'll end with 717 points");
}

TEST_CASE("a pace that runs out early shows the date and is Over, or Watch within 3 days of the end") {
    // Over: used 1,220.00, balance 1,397.00; runs out 139700 * 30 / 122000 = 34.3 -> 34 days after
    // Feb 2 = Mon, Mar 8, which is 11 days early (> 3). Safe: 139700 / 46 = 3036.9 -> 30.36, x7 = 212.52.
    Wired over;
    winterUsing(over.model, 62000, 60000);
    const DiningScreen o = screenOf(over.model, kFeb2);
    CHECK(o.pointsLeft == "1,397.00");
    CHECK(o.projection == "At this pace you'll run out around Mon, Mar 8");
    CHECK(o.status == BudgetStatus::Over);
    CHECK(o.statusText == "Over");
    CHECK(o.safePace == "That's 30.36 a day, or 212.52 a week, until finals end Mar 19.");

    // Watch: used 1,070.00, balance 1,547.00; 154700 * 30 / 107000 = 43.4 -> 43 days after Feb 2 =
    // Wed, Mar 17, only 2 days early (not more than 3).
    Wired watch;
    winterUsing(watch.model, 47000, 60000);
    const DiningScreen v = screenOf(watch.model, kFeb2);
    CHECK(v.projection == "At this pace you'll run out around Wed, Mar 17");
    CHECK(v.status == BudgetStatus::Watch);
    CHECK(v.statusText == "Watch");
}

TEST_CASE("a negative balance is shown with a minus sign, flagged, and Over") {
    // Apartment 336.00 and 348.50 spent: balance -12.50.
    Wired w;
    addQuarter(w.model, winter(0, 0, "Apartment", 33600));
    addPurchase(w.model, d(2027, 1, 10), 34850);
    const DiningScreen s = screenOf(w.model, kFeb2);

    CHECK(s.pointsLeft == "-12.50");
    CHECK(s.negative);
    CHECK(s.status == BudgetStatus::Over);
    CHECK(s.statusText == "Over");
}

TEST_CASE("the Fall heads-up names the next quarter and counts the points past the 100 that carry") {
    // Fall: 82 days. Dec 3 is day 74 (left 9). Used 2,200.00, balance 417.00.
    // Safe: 41700 / 9 = 4633.3 -> 46.33, x7 = 324.31. Your pace: 220000 / 74 = 2972.97 -> 29.73.
    // Projection: 41700 - 220000 * 9 / 74 = 14943.2 -> 149 points; lost: 149.43 - 100 = 49.43 -> 49.
    Wired w;
    lateFall(w.model);
    const DiningScreen s = screenOf(w.model, kDec3);

    CHECK(s.title == "Fall 2026" + kDot + "Preferred");
    CHECK(s.pointsHeading == "Points left" + kHeadingSeparator + "Thu, Dec 3");
    CHECK(s.pointsLeft == "417.00");
    CHECK(s.statusText == "On track");
    CHECK(s.safePace == "That's 46.33 a day, or 324.31 a week, until finals end Dec 11.");
    CHECK(s.yourPace == "You're using 29.73 a day");
    CHECK(s.projection == "At this pace you'll end with 149 points");
    CHECK(s.headsUp == "About 49 points won't carry over. Up to 100 roll into Winter; the rest are lost.");
}

TEST_CASE("the heads-up appears on the 20th day before the end and not on the 21st") {
    // Winter ends Mar 19: Feb 27 is end - 20 (shown), Feb 26 is end - 21 (hidden). Winter's carry
    // goes into Spring. Used 900.00, so a large loss on both days (the count itself is not pinned).
    Wired w;
    midWinter(w.model);

    const DiningScreen shown = screenOf(w.model, d(2027, 2, 27));
    CHECK(shown.headsUp.startsWith("About "));
    CHECK(shown.headsUp.endsWith(" points won't carry over. Up to 100 roll into Spring; the rest are lost."));

    CHECK(screenOf(w.model, d(2027, 2, 26)).headsUp.isEmpty());
    CHECK(screenOf(w.model, d(2027, 2, 2)).headsUp.isEmpty());
}

TEST_CASE("no heads-up when the loss rounds to less than one point") {
    // Apartment Fall 336.00, 210.00 used by Dec 3 (balance 126.00): projection
    // 12600 - 21000 * 9 / 74 = 10046 -> only 46 cents above the 100 that carry, which rounds to 0.
    Wired w;
    addQuarter(w.model, fall("Apartment", 33600));
    addPurchase(w.model, d(2026, 10, 1), 21000);
    CHECK(screenOf(w.model, kDec3).headsUp.isEmpty());
}

TEST_CASE("the Spring heads-up warns about every point and shows a dollar amount") {
    // Apartment 336.00, 186.00 used by May 30 (day 62 of 73, left 12): balance 150.00. Safe:
    // 15000 / 12 = 12.50, x7 = 87.50. Your pace 18600 / 62 = 3.00. Projection 15000 - 18600 * 12 / 62
    // = 11400 -> 114 points; Spring loses all of it.
    Wired w;
    addQuarter(w.model, spring());
    addPurchase(w.model, d(2027, 4, 15), 18600);
    const DiningScreen s = screenOf(w.model, d(2027, 5, 30));

    CHECK(s.title == "Spring 2027" + kDot + "Apartment");
    CHECK(s.pointsLeft == "150.00");
    CHECK(s.safePace == "That's 12.50 a day, or 87.50 a week, until finals end Jun 10.");
    CHECK(s.yourPace == "You're using 3.00 a day");
    CHECK(s.projection == "At this pace you'll end with 114 points");
    CHECK(s.headsUp == "All points left after Jun 10 are lost. At this pace that's 114 points, about $114.");
}

TEST_CASE("a Custom quarter named Fall uses the Spring rule") {
    // The Fall numbers above, but Custom: 149 points projected, all of it lost.
    Wired w;
    lateFall(w.model, "Custom");
    CHECK(screenOf(w.model, kDec3).headsUp ==
          "All points left after Dec 11 are lost. At this pace that's 149 points, about $149.");
}

TEST_CASE("a Grad Winter quarter rolls up to 100 points into Spring") {
    // Grad 336.00 in Winter (Jan 4 to Mar 19, 75 days), 183.00 used on Jan 10. Mar 5 is day 61, 15 left
    // (inside the 20-day window). Balance 33600 - 18300 = 15300. Projection 15300 - 18300 * 15 / 61
    // = 15300 - 4500 = 10800 -> 108 points. Grad carries Winter into Spring, so 10800 - 10000 = 800
    // cents is lost: 8 points.
    Wired w;
    addQuarter(w.model, winter(0, 0, "Grad", 33600));
    addPurchase(w.model, d(2027, 1, 10), 18300);
    const DiningScreen s = screenOf(w.model, d(2027, 3, 5));

    CHECK(s.title == "Winter 2027" + kDot + "Grad");
    CHECK(s.pointsLeft == "153.00");
    CHECK(s.projection == "At this pace you'll end with 108 points");
    CHECK(s.headsUp == "About 8 points won't carry over. Up to 100 roll into Spring; the rest are lost.");
}

TEST_CASE("the Law Fall semester heads-up says up to 100 roll into Spring") {
    // Law 504.00 = 50400 in the Fall semester (Aug 17 to Dec 18 2026, 124 days). Dec 1 is day 107 with
    // 18 days left (inside the last 21). 107.00 used on Oct 1 is 100 a day: balance 50400 - 10700 = 39700.
    // Projection 39700 - 10700 * 18 / 107 = 39700 - 1800 = 37900 -> 379 points. Law Fall carries into
    // Spring, so 37900 - 10000 = 27900 cents is lost: 279 points.
    Wired w;
    addQuarter(w.model, makeQuarter("Fall 2026 semester", d(2026, 8, 17), d(2026, 12, 18), 50400, "Law"));
    addPurchase(w.model, d(2026, 10, 1), 10700);
    const DiningScreen s = screenOf(w.model, d(2026, 12, 1));

    CHECK(s.title == "Fall 2026 semester" + kDot + "Law");
    CHECK(s.pointsLeft == "397.00");
    CHECK(s.projection == "At this pace you'll end with 379 points");
    CHECK(s.headsUp == "About 279 points won't carry over. Up to 100 roll into Spring; the rest are lost.");
}

TEST_CASE("the Law Spring semester heads-up says every point is lost") {
    // Law 504.00 = 50400 in the Spring semester (Jan 11 to May 19 2027, 129 days). May 5 is day 115 with
    // 15 days left (inside the last 21). 115.00 used on Feb 1 is 100 a day: balance 50400 - 11500 = 38900.
    // Projection 38900 - 11500 * 15 / 115 = 38900 - 1500 = 37400 -> 374 points, all of it lost.
    Wired w;
    addQuarter(w.model, makeQuarter("Spring 2027 semester", d(2027, 1, 11), d(2027, 5, 19), 50400, "Law"));
    addPurchase(w.model, d(2027, 2, 1), 11500);
    const DiningScreen s = screenOf(w.model, d(2027, 5, 5));

    CHECK(s.title == "Spring 2027 semester" + kDot + "Law");
    CHECK(s.pointsLeft == "389.00");
    CHECK(s.projection == "At this pace you'll end with 374 points");
    CHECK(s.headsUp == "All points left after May 19 are lost. At this pace that's 374 points, about $374.");
}

TEST_CASE("a projection below zero shows the run out around form, even when it lands on the last day") {
    // Winter, Preferred 2617.00 = 261700, 104680 used on Jan 10, today Feb 2 (day 30, 46 days left).
    // Balance 157020. Runs out after floor(157020 * 30 / 104680) = floor(45.0) = 45 days: Feb 2 + 45 = Fri,
    // Mar 19, the last day. Projection 157020 - 104680 * 46 / 30 = -3485.33, below 0, so the run-out
    // date is shown (round 2: it used to be shown only before the end). 0 days early is Watch.
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 1, 10), 104680);
    const DiningScreen s = screenOf(w.model, kFeb2);

    CHECK(s.pointsLeft == "1,570.20");
    CHECK(s.projection == "At this pace you'll run out around Fri, Mar 19");
    CHECK(s.status == BudgetStatus::Watch);
    CHECK(s.statusText == "Watch");
}

TEST_CASE("the chart has the quarter's days, points left per day, and the opening points as its start") {
    // Winter: 75 days. Day 1 is Jan 4, so Feb 2 is day 30. 2,617.00 until the 300.00 purchase on
    // Jan 10 (day 7, index 6), then 2,317.00, then 1,717.00 from Jan 20 (day 17, index 16).
    Wired w;
    midWinter(w.model);
    const DiningChart &c = screenOf(w.model, kFeb2).chart;

    CHECK(c.dayCount == 75);
    REQUIRE(c.values.size() == 30);
    CHECK(c.values.at(0) == doctest::Approx(2617.0));
    CHECK(c.values.at(5) == doctest::Approx(2617.0));
    CHECK(c.values.at(6) == doctest::Approx(2317.0));
    CHECK(c.values.at(15) == doctest::Approx(2317.0));
    CHECK(c.values.at(16) == doctest::Approx(1717.0));
    CHECK(c.values.at(29) == doctest::Approx(1717.0));
    CHECK(c.referenceStart == doctest::Approx(2617.0));
    CHECK(c.top >= 2617.0);
    CHECK(c.topTick == "2,617");
    CHECK(c.middleTick == "1,309");
    CHECK(c.firstLabel == "Jan 4");
    CHECK(c.lastLabel == "Mar 19");
}

TEST_CASE("the chart's opening points include the carried points") {
    Wired w;
    addQuarter(w.model, winter(4000));
    const DiningChart &c = screenOf(w.model, d(2027, 1, 10)).chart;
    CHECK(c.referenceStart == doctest::Approx(2657.0));
    CHECK(c.values.at(0) == doctest::Approx(2657.0));
}

TEST_CASE("recent rows spell out titles, details and amounts, newest first, later entry first on a tie") {
    // Resident: 300.00 purchase (Jan 10); wallet says 2,304.70 on Jan 20 when 2,317.00 was logged,
    // so the adjustment is -12.30 (12.30 unlogged); 12.50 purchase Jan 28. Resident balance
    // 2,304.70 - 12.50 = 2,292.20. Dining Plus: -4.50 (Jan 25), +25.00 (Jan 28) = 20.50; the wallet
    // says 50.00 on Jan 30: adjustment +29.50, balance 50.00. Purchases are expenses, so the Jan 28
    // purchase is the later entry on its tie with the top-up (the ledger lists entries first).
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 1, 10), 30000, "Benson");
    addAdjustment(w.model, DiningWallet::Resident, d(2027, 1, 20), -1230);
    addPlusPurchase(w.model, d(2027, 1, 25), 450, "The Cellar Market");
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 1, 28), 2500);
    addPurchase(w.model, d(2027, 1, 28), 1250, "Benson");
    addAdjustment(w.model, DiningWallet::DiningPlus, d(2027, 1, 30), 2950);
    const DiningScreen s = screenOf(w.model, kFeb2);

    CHECK(s.pointsLeft == "2,292.20");
    CHECK(s.diningPlus == "50.00");
    REQUIRE(s.recent.size() == 6);
    CHECK(s.recent.at(0).title == "Balance update");
    CHECK(s.recent.at(0).detail == "Sat, Jan 30" + kDot + "Dining Plus");
    CHECK(s.recent.at(0).amount == "= 50.00");
    CHECK(s.recent.at(1).title == "Benson");
    CHECK(s.recent.at(1).detail == "Thu, Jan 28");
    CHECK(s.recent.at(1).amount == "-12.50");
    CHECK(s.recent.at(2).title == "Dining Plus added");
    CHECK(s.recent.at(2).detail == "Thu, Jan 28");
    CHECK(s.recent.at(2).amount == "+25.00");
    CHECK(s.recent.at(3).title == "The Cellar Market");
    CHECK(s.recent.at(3).detail == "Mon, Jan 25" + kDot + "Dining Plus");
    CHECK(s.recent.at(3).amount == "-4.50");
    CHECK(s.recent.at(4).title == "Balance update");
    CHECK(s.recent.at(4).detail == "Wed, Jan 20" + kDot + "12.30 unlogged");
    CHECK(s.recent.at(4).amount == "= 2,304.70");
    CHECK(s.recent.at(5).title == "Benson");
    CHECK(s.recent.at(5).detail == "Sun, Jan 10");
    CHECK(s.recent.at(5).amount == "-300.00");
}

TEST_CASE("a purchase with no place is titled Purchase, and recent shows at most 10 rows") {
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 1, 4), 100);  // the oldest of 13, no place
    for (int day = 5; day <= 16; ++day) addPurchase(w.model, d(2027, 1, day), 100, QString("P%1").arg(day));
    const DiningScreen s = screenOf(w.model, kFeb2);

    REQUIRE(s.recent.size() == 10);
    CHECK(s.recent.at(0).title == "P16");
    CHECK(s.recent.at(9).title == "P7");

    Wired one;
    addQuarter(one.model, winter());
    addPurchase(one.model, d(2027, 1, 5), 100);
    const DiningScreen t = screenOf(one.model, kFeb2);
    REQUIRE(t.recent.size() == 1);
    CHECK(t.recent.at(0).title == "Purchase");
}

TEST_CASE("before the quarter starts the page says when it starts and shows the opening points") {
    Wired w;
    addQuarter(w.model, winter());
    const DiningScreen s = screenOf(w.model, d(2026, 12, 20));  // a Sunday

    CHECK(s.hasQuarter);
    CHECK(s.title == "Winter 2027" + kDot + "Preferred");
    CHECK(s.pointsHeading == "Points left" + kHeadingSeparator + "Sun, Dec 20");
    CHECK(s.pointsLeft == "2,617.00");
    CHECK(s.safePace == "Winter 2027 starts Mon, Jan 4.");
    CHECK(s.yourPace.isEmpty());
    CHECK(s.projection.isEmpty());
    CHECK(s.headsUp.isEmpty());
    CHECK(s.nextQuarter.isEmpty());
}

TEST_CASE("after the quarter ends the page says so, warns about the loss, and offers the next quarter") {
    // Fall's balance at its end is 417.00, so 317.00 is past the 100 that carry. A preset
    // (Winter 2027) follows Dec 14, so the next-quarter text names it.
    Wired w;
    lateFall(w.model);
    const DiningScreen s = screenOf(w.model, d(2026, 12, 14));

    CHECK(s.pointsLeft == "417.00");
    CHECK(s.safePace == "Fall 2026 ended Dec 11.");
    // Round 2: after the end there is no pace and no projection, only the points, the heads-up and the next quarter.
    CHECK(s.yourPace.isEmpty());
    CHECK(s.projection.isEmpty());
    CHECK(s.statusText == "On track");
    CHECK(s.headsUp == "About 317 points won't carry over. Up to 100 roll into Winter; the rest are lost.");
    CHECK(s.nextQuarter == "Set up Winter 2027");

    // No preset follows Spring 2027's end.
    Wired spr;
    addQuarter(spr.model, spring());
    const DiningScreen t = screenOf(spr.model, d(2027, 6, 12));
    CHECK(t.safePace == "Spring 2027 ended Jun 10.");
    CHECK(t.yourPace.isEmpty());
    CHECK(t.projection.isEmpty());
    CHECK(t.nextQuarter == "Set up next quarter");
}

TEST_CASE("the current quarter is the one holding today, else the earliest upcoming, else the latest ended") {
    Wired w;
    addQuarter(w.model, winter());  // added out of date order on purpose
    addQuarter(w.model, fall());
    addQuarter(w.model, spring());

    CHECK(screenOf(w.model, kFeb2).title.startsWith("Winter 2027"));
    CHECK(screenOf(w.model, d(2027, 1, 4)).title.startsWith("Winter 2027"));
    CHECK(screenOf(w.model, d(2027, 3, 19)).title.startsWith("Winter 2027"));
    // A break between two quarters: the earliest upcoming one (Winter, not Spring), not the one that just ended.
    // Round 2 changed this: it used to be Fall, the quarter that just ended.
    const DiningScreen gap = screenOf(w.model, d(2026, 12, 20));
    CHECK(gap.title.startsWith("Winter 2027"));
    CHECK(gap.safePace == "Winter 2027 starts Mon, Jan 4.");
    // Before all of them: the first to start.
    const DiningScreen before = screenOf(w.model, d(2026, 8, 1));
    CHECK(before.title.startsWith("Fall 2026"));
    CHECK(before.safePace == "Fall 2026 starts Mon, Sep 21.");
    // After all of them: the last to end.
    const DiningScreen after = screenOf(w.model, d(2027, 7, 1));
    CHECK(after.title.startsWith("Spring 2027"));
    CHECK(after.safePace == "Spring 2027 ended Jun 10.");
}

TEST_CASE("during the break after Fall, a saved Winter is shown and nothing asks to set it up again") {
    // Fall (ended Dec 11) and Winter (starts Jan 4) are both saved; today Dec 15 is in the break.
    // Winter is upcoming, so it is the shown quarter: no next-quarter prompt, and the Home card says when it starts.
    Wired w;
    addQuarter(w.model, fall());
    addQuarter(w.model, winter());
    const DiningScreen s = screenOf(w.model, d(2026, 12, 15));

    CHECK(s.title == "Winter 2027" + kDot + "Preferred");
    CHECK(s.safePace == "Winter 2027 starts Mon, Jan 4.");
    CHECK(s.nextQuarter.isEmpty());
    CHECK(homeOf(w.model, d(2026, 12, 15)).dining.line == "Starts Mon, Jan 4");

    // With only Fall saved, Fall stays the shown quarter and the prompt is still there.
    Wired onlyFall;
    addQuarter(onlyFall.model, fall());
    CHECK(screenOf(onlyFall.model, d(2026, 12, 15)).nextQuarter == "Set up Winter 2027");
}

TEST_CASE("the screen carries the shown quarter's start and end dates, invalid with no quarter") {
    Wired w;
    addQuarter(w.model, fall());
    addQuarter(w.model, winter());

    const DiningScreen inWinter = screenOf(w.model, kFeb2);
    CHECK(inWinter.start == d(2027, 1, 4));
    CHECK(inWinter.end == d(2027, 3, 19));

    // The break with Winter saved shows Winter's dates.
    const DiningScreen gap = screenOf(w.model, d(2026, 12, 15));
    CHECK(gap.start == d(2027, 1, 4));
    CHECK(gap.end == d(2027, 3, 19));

    // An ended quarter with nothing upcoming still shows its own dates.
    Wired ended;
    addQuarter(ended.model, fall());
    const DiningScreen afterFall = screenOf(ended.model, d(2026, 12, 15));
    CHECK(afterFall.start == d(2026, 9, 21));
    CHECK(afterFall.end == d(2026, 12, 11));

    Wired none;
    const DiningScreen empty = screenOf(none.model, kFeb2);
    CHECK_FALSE(empty.start.isValid());
    CHECK_FALSE(empty.end.isValid());
}

TEST_CASE("with fewer than 7 days left the weekly figure is dropped, with exactly 7 it stays") {
    // Fall ends Dec 11, both ends counted. Fall is 2617.00 = 261700.
    // 2 days left (Dec 10, 11): 251700 used, balance 100.00, 10000 / 2 = 50.00 a day, no week.
    Wired two;
    addQuarter(two.model, fall());
    addPurchase(two.model, d(2026, 10, 1), 251700);
    const DiningScreen s2 = screenOf(two.model, d(2026, 12, 10));
    CHECK(s2.pointsLeft == "100.00");
    CHECK(s2.safePace == "That's 50.00 a day until finals end Dec 11.");

    // 6 days left (Dec 6..11): 201700 used, balance 600.00, 60000 / 6 = 100.00 a day, still no week.
    Wired six;
    addQuarter(six.model, fall());
    addPurchase(six.model, d(2026, 10, 1), 201700);
    CHECK(screenOf(six.model, d(2026, 12, 6)).safePace == "That's 100.00 a day until finals end Dec 11.");

    // 7 days left (Dec 5..11): 191700 used, balance 700.00, 70000 / 7 = 100.00 a day, x7 = 700.00 a week.
    Wired seven;
    addQuarter(seven.model, fall());
    addPurchase(seven.model, d(2026, 10, 1), 191700);
    CHECK(screenOf(seven.model, d(2026, 12, 5)).safePace ==
          "That's 100.00 a day, or 700.00 a week, until finals end Dec 11.");
}

TEST_CASE("with no quarter the screen says there is none") {
    Wired w;
    CHECK_FALSE(screenOf(w.model, kFeb2).hasQuarter);
}

// ---- The Home card --------------------------------------------------------------------

TEST_CASE("the Home card is Prompt with no quarter, Quarter with one, and Hidden once hidden") {
    Wired w;
    CHECK(homeOf(w.model, kDec3).dining.state == DiningCard::State::Prompt);

    lateFall(w.model);
    CHECK(homeOf(w.model, kDec3).dining.state == DiningCard::State::Quarter);

    w.model.setDiningCardHidden(true);  // hidden wins over a quarter
    CHECK(homeOf(w.model, kDec3).dining.state == DiningCard::State::Hidden);

    BudgetModel empty;
    empty.setDiningCardHidden(true);
    CHECK(homeOf(empty, kDec3).dining.state == DiningCard::State::Hidden);
}

TEST_CASE("the Quarter card shows the heading, points, weekly pace and status") {
    // The Fall numbers: 417.00 left, 324.31 a week until Dec 11.
    Wired w;
    lateFall(w.model);
    const DiningCard card = homeOf(w.model, kDec3).dining;

    CHECK(card.heading == "Dining points" + kHeadingSeparator + "Thu, Dec 3");
    CHECK(card.amount == "417.00");
    CHECK(card.line == "324.31 a week until Dec 11");
    CHECK(card.status == BudgetStatus::OnTrack);
    CHECK(card.statusText == "On track");
    CHECK_FALSE(card.negative);
}

TEST_CASE("the card's line drops the week with fewer than 7 days left and keeps it with exactly 7") {
    // Same balances as the screen test above: 2 days left (Dec 10) is 100.00 / 2 = 50.00 a day;
    // 7 days left (Dec 5) is 700.00 / 7 = 100.00 a day, x7 = 700.00 a week.
    Wired two;
    addQuarter(two.model, fall());
    addPurchase(two.model, d(2026, 10, 1), 251700);
    CHECK(homeOf(two.model, d(2026, 12, 10)).dining.line == "50.00 a day until Dec 11");

    Wired seven;
    addQuarter(seven.model, fall());
    addPurchase(seven.model, d(2026, 10, 1), 191700);
    CHECK(homeOf(seven.model, d(2026, 12, 5)).dining.line == "700.00 a week until Dec 11");
}

TEST_CASE("the card's line before the start and after the end") {
    Wired before;
    addQuarter(before.model, winter());
    const DiningCard b = homeOf(before.model, d(2026, 12, 20)).dining;
    CHECK(b.state == DiningCard::State::Quarter);
    CHECK(b.amount == "2,617.00");
    CHECK(b.line == "Starts Mon, Jan 4");

    Wired after;
    lateFall(after.model);
    CHECK(homeOf(after.model, d(2026, 12, 14)).dining.line == "Fall 2026 ended Dec 11");
}

TEST_CASE("setDiningCardHidden saves the flag, shows the screen, and the card returns when shown again") {
    Stored s;
    s.display.screens.clear();

    CHECK_FALSE(s.controller.diningCardHidden());
    CHECK(s.controller.setDiningCardHidden(true));
    CHECK(s.controller.diningCardHidden());
    CHECK_FALSE(s.display.screens.empty());
    s.closeStore();
    CHECK(reopen(s.tmp.path()).diningCardHidden());
    s.openStore();
    CHECK(s.controller.homeScreen(kDec3).dining.state == DiningCard::State::Hidden);

    CHECK(s.controller.setDiningCardHidden(false));
    CHECK_FALSE(s.controller.diningCardHidden());
    s.closeStore();
    CHECK_FALSE(reopen(s.tmp.path()).diningCardHidden());
    CHECK(s.controller.homeScreen(kDec3).dining.state == DiningCard::State::Prompt);
}

// ---- Setting up a quarter -------------------------------------------------------------

TEST_CASE("the setup form lists the six presets then Custom and fills in today's preset quarter") {
    Wired w;
    const DiningSetupForm f = w.controller.diningSetupForm(kDec3);

    CHECK(f.editing == -1);
    REQUIRE(f.plans.size() == 7);
    CHECK(f.plans.at(0).plan == "Preferred");
    CHECK(f.plans.at(0).points == "2617.00");
    CHECK(f.plans.at(1).plan == "Basic");
    CHECK(f.plans.at(1).points == "2237.00");
    CHECK(f.plans.at(2).plan == "Junior/Senior");
    CHECK(f.plans.at(2).points == "1536.00");
    CHECK(f.plans.at(3).plan == "Apartment");
    CHECK(f.plans.at(3).points == "336.00");
    CHECK(f.plans.at(4).plan == "Grad");
    CHECK(f.plans.at(4).points == "336.00");
    CHECK(f.plans.at(5).plan == "Law");
    CHECK(f.plans.at(5).points == "504.00");
    CHECK(f.plans.at(6).plan == "Custom");
    CHECK(f.plans.at(6).points.isEmpty());
    CHECK(f.name == "Fall 2026");
    CHECK(f.start == d(2026, 9, 21));
    CHECK(f.end == d(2026, 12, 11));

    // In a break the next quarter is filled in.
    CHECK(w.controller.diningSetupForm(d(2026, 12, 20)).name == "Winter 2027");
}

TEST_CASE("each setup plan option carries the term it fills in: Grad the quarter, Law the semester, Custom none") {
    // Today 2026-10-01 is inside Fall 2026 (Sep 21 to Dec 11) and inside the Law Fall semester (Aug 17 to Dec 18).
    Wired w;
    const DiningSetupForm f = w.controller.diningSetupForm(d(2026, 10, 1));
    REQUIRE(f.plans.size() == 7);
    for (int i : {0, 1, 2, 3, 4}) {  // Preferred, Basic, Junior/Senior, Apartment, Grad
        CAPTURE(i);
        CHECK(f.plans.at(i).name == "Fall 2026");
        CHECK(f.plans.at(i).start == d(2026, 9, 21));
        CHECK(f.plans.at(i).end == d(2026, 12, 11));
    }
    CHECK(f.plans.at(5).plan == "Law");
    CHECK(f.plans.at(5).name == "Fall 2026 semester");
    CHECK(f.plans.at(5).start == d(2026, 8, 17));
    CHECK(f.plans.at(5).end == d(2026, 12, 18));
    CHECK(f.plans.at(6).plan == "Custom");
    CHECK(f.plans.at(6).name.isEmpty());
    CHECK_FALSE(f.plans.at(6).start.isValid());
    CHECK_FALSE(f.plans.at(6).end.isValid());
    CHECK(f.plans.at(6).points.isEmpty());
}

TEST_CASE("outside the preset dates the setup form fills in no name or dates") {
    Wired w;
    const DiningSetupForm f = w.controller.diningSetupForm(d(2028, 1, 10));
    CHECK(f.plans.size() == 7);
    CHECK(f.name.isEmpty());
    CHECK_FALSE(f.start.isValid());
    CHECK_FALSE(f.end.isValid());
}

TEST_CASE("the setup form carries up to 100 points from a Fall or Winter quarter that just ended") {
    // Fall ends Dec 11 with 417.00; Winter starts Jan 4, 24 days later: carry min(100, 417) = 100.00.
    Wired w;
    lateFall(w.model);
    const DiningSetupForm f = w.controller.diningSetupForm(d(2026, 12, 20));
    CHECK(f.name == "Winter 2027");
    CHECK(f.carried == "100.00");

    // Apartment Fall 336.00 with 286.00 used: 50.00 left carries 50.00.
    Wired small;
    addQuarter(small.model, fall("Apartment", 33600));
    addPurchase(small.model, d(2026, 10, 1), 28600);
    CHECK(small.controller.diningSetupForm(d(2026, 12, 20)).carried == "50.00");
}

TEST_CASE("the setup form carries a Grad or Law Fall term's points into the next term") {
    // Grad Fall ended Dec 11 with 336.00 - 100.00 = 236.00 left; Winter starts Jan 4, 24 days later:
    // carry min(100, 236) = 100.00.
    Wired grad;
    addQuarter(grad.model, fall("Grad", 33600));
    addPurchase(grad.model, d(2026, 10, 1), 10000);
    const DiningSetupForm g = grad.controller.diningSetupForm(d(2026, 12, 20), false);
    CHECK(g.name == "Winter 2027");
    CHECK(g.carried == "100.00");

    // Law Fall semester ended Dec 18 with 504.00 - 461.50 = 42.50 left; Winter starts Jan 4, 17 days
    // later: carry min(100, 42.50) = 42.50.
    Wired law;
    addQuarter(law.model, makeQuarter("Fall 2026 semester", d(2026, 8, 17), d(2026, 12, 18), 50400, "Law"));
    addPurchase(law.model, d(2026, 10, 1), 46150);
    CHECK(law.controller.diningSetupForm(d(2026, 12, 25), false).carried == "42.50");
}

TEST_CASE("the setup form carries nothing for a Custom or Spring quarter, or one more than 30 days old") {
    const auto nothing = [](const QString &text) { return text.isEmpty() || text == "0.00" || text == "0"; };

    Wired custom;
    lateFall(custom.model, "Custom");
    CHECK(nothing(custom.controller.diningSetupForm(d(2026, 12, 20)).carried));

    // Fall ended Dec 11; Spring starts Mar 30, 109 days later.
    Wired old;
    lateFall(old.model);
    CHECK(nothing(old.controller.diningSetupForm(d(2027, 4, 1)).carried));

    // Spring never carries.
    Wired spr;
    addQuarter(spr.model, spring());
    CHECK(nothing(spr.controller.diningSetupForm(d(2027, 6, 12)).carried));
}

TEST_CASE("editing the current quarter fills the form with its own values") {
    Wired w;
    addQuarter(w.model, winter(4000, 15000, "Basic", 223700));
    const DiningSetupForm f = w.controller.diningSetupForm(kFeb2, true);

    CHECK(f.editing == 0);
    CHECK(f.plan == "Basic");
    CHECK(f.name == "Winter 2027");
    CHECK(f.points == "2237.00");
    CHECK(f.carried == "40.00");
    CHECK(f.setAside == "150.00");
    CHECK(f.start == d(2027, 1, 4));
    CHECK(f.end == d(2027, 3, 19));
    CHECK(f.plans.size() == 7); // six presets then Custom (Grad and Law added)
}

namespace {
DiningQuarterEntry winterEntry() {
    DiningQuarterEntry e;
    e.plan = "Preferred";
    e.name = "Winter 2027";
    e.pointsText = "2617.00";
    e.carriedText = "40.00";
    e.setAsideText = "150.00";
    e.start = d(2027, 1, 4);
    e.end = d(2027, 3, 19);
    return e;
}
}  // namespace

TEST_CASE("saveDiningQuarter adds a quarter, then edits it by index") {
    Wired w;
    CHECK(w.controller.saveDiningQuarter(winterEntry()));
    CHECK(w.lastMessage() == "Quarter saved.");
    CHECK_FALSE(w.lastWasError());
    REQUIRE(w.model.diningQuarters().size() == 1);
    const DiningQuarter &q = w.model.diningQuarters().at(0);
    CHECK(q.name == "Winter 2027");
    CHECK(q.plan == "Preferred");
    CHECK(q.startingCents == 261700);
    CHECK(q.carriedCents == 4000);
    CHECK(q.setAsideCents == 15000);
    CHECK(q.start == d(2027, 1, 4));
    CHECK(q.end == d(2027, 3, 19));

    DiningQuarterEntry edit = winterEntry();
    edit.editing = 0;
    edit.plan = "Basic";
    edit.name = "Winter 2027 (edited)";
    edit.pointsText = "2237.00";
    CHECK(w.controller.saveDiningQuarter(edit));
    REQUIRE(w.model.diningQuarters().size() == 1);
    CHECK(w.model.diningQuarters().at(0).name == "Winter 2027 (edited)");
    CHECK(w.model.diningQuarters().at(0).startingCents == 223700);
}

TEST_CASE("saveDiningQuarter refuses bad points, too many carried points, bad dates and overlaps") {
    const auto refused = [](DiningQuarterEntry e, bool withNeighbour = false) {
        Wired w;
        if (withNeighbour) addQuarter(w.model, fall());
        const qsizetype before = w.model.diningQuarters().size();
        CHECK_FALSE(w.controller.saveDiningQuarter(e));
        CHECK(w.lastWasError());
        CHECK(w.model.diningQuarters().size() == before);
    };
    DiningQuarterEntry badPoints = winterEntry();
    badPoints.pointsText = "abc";
    refused(badPoints);
    DiningQuarterEntry badCarried = winterEntry();
    badCarried.carriedText = "150.00";  // over the 100 that carry
    refused(badCarried);
    DiningQuarterEntry backwards = winterEntry();
    backwards.end = d(2027, 1, 3);
    refused(backwards);
    DiningQuarterEntry overlap = winterEntry();
    overlap.start = d(2026, 12, 11);  // Fall's last day
    refused(overlap, true);
}

// ---- Logging --------------------------------------------------------------------------

TEST_CASE("a Dining points expense saves with no quarter or outside it but a Resident balance update does not") {
    // No quarter at all: the expense saves, moves no balance, and the update is still refused.
    Wired none;
    CHECK(none.controller.addExpense("12.50", kFeb2, "Dining points", {}, "Benson"));
    CHECK(none.lastMessage() == "Expense saved.");
    CHECK_FALSE(none.lastWasError());
    CHECK_FALSE(none.controller.updateDiningBalance("100.00", kFeb2, false));
    CHECK(none.lastMessage() == "Set up your quarter first.");
    CHECK(none.model.diningEntries().isEmpty());
    CHECK(none.model.expenses().size() == 1);

    // A quarter, and a date the day before and the day after it.
    Wired w;
    addQuarter(w.model, winter());
    for (const QDate &outside : {d(2027, 1, 3), d(2027, 3, 20)}) {
        CAPTURE(outside);
        CHECK(w.controller.addExpense("12.50", outside, "Dining points", {}, "Benson"));
        CHECK(w.lastMessage() == "Expense saved.");
        CHECK_FALSE(w.lastWasError());
        CHECK_FALSE(w.controller.updateDiningBalance("100.00", outside, false));
        CHECK(w.lastMessage() == "That date is outside your quarter.");
    }
    CHECK(w.model.diningEntries().isEmpty());
    CHECK(w.model.expenses().size() == 2);
    CHECK(screenOf(w.model, kFeb2).pointsLeft == "2,617.00");

    // The first and last day are inside: the expense moves the balance, the update saves.
    CHECK(w.controller.addExpense("12.50", d(2027, 1, 4), "Dining points", {}, "Benson"));
    CHECK(w.lastMessage() == "Expense saved. 2,604.50 points left.");
    CHECK(w.controller.updateDiningBalance("100.00", d(2027, 3, 19), false));
    CHECK(w.lastMessage() == "Balance updated.");
    CHECK(w.model.expenses().size() == 3);
    CHECK(w.model.diningEntries().size() == 1);

    // Dining Plus never expires, so its expenses and updates need no quarter.
    Wired plus;
    CHECK(plus.controller.updateDiningBalance("20.00", kFeb2, true));
    CHECK(plus.controller.addExpense("4.50", kFeb2, "Dining points", {}, "The Cellar Market", true));
    CHECK(plus.model.expenses().size() == 1);
    CHECK(plus.model.diningEntries().size() == 1);
}

TEST_CASE("points expenses and balance updates store the amounts and never touch spending or budgets") {
    // 12.50 points and 4.50 Dining Plus on Feb 1, then the wallet says 2,000.00 points: the balance
    // at the end of Feb 1 is 2,617.00 - 12.50 = 2,604.50, so the adjustment is -604.50.
    Wired w;
    addQuarter(w.model, winter());
    REQUIRE(w.controller.createBudget("Dining points", "250.00", d(2027, 1, 4), d(2027, 3, 19)));

    CHECK(w.controller.addExpense("12.50", d(2027, 2, 1), "Dining points", {}, "  Benson "));
    CHECK(w.controller.addExpense("4.50", d(2027, 2, 1), "Dining points", {}, "The Cellar Market", true));
    CHECK(w.controller.updateDiningBalance("2000.00", d(2027, 2, 1), false));

    REQUIRE(w.model.expenses().size() == 2);
    CHECK(w.model.expenses().at(0).amountCents.toString() == "1250");
    CHECK(w.model.expenses().at(0).name == "Benson");
    CHECK(w.model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    CHECK(w.model.expenses().at(1).paidWith == ExpensePayment::DiningPlus);
    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).kind == DiningEntryKind::Adjustment);
    CHECK(w.model.diningEntries().at(0).wallet == DiningWallet::Resident);
    CHECK(w.model.diningEntries().at(0).cents == -60450);
    CHECK(screenOf(w.model, kFeb2).pointsLeft == "2,000.00");

    REQUIRE(w.model.budgets().size() == 1);
    CHECK(w.model.budgets().at(0).amountCents == 25000);
    CHECK(w.controller.screen().totalSpending == "$0.00");
    CHECK(w.controller.homeScreen(kFeb2).weeks.total == "$0.00");
    CHECK(w.controller.spendingScreen(SpendingPeriod::Month, kFeb2).totalSpent == "$0.00");
}

TEST_CASE("a Dining Plus top-up adds an entry and a Dining points expense, and only the expense counts as spending") {
    Wired w;
    CHECK(w.controller.addDiningPlus("25.00", d(2027, 2, 1)));
    CHECK(w.lastMessage() == "Dining Plus added.");
    CHECK_FALSE(w.lastWasError());

    REQUIRE(w.model.diningEntries().size() == 1);
    const DiningEntry &e = w.model.diningEntries().at(0);
    CHECK(e.kind == DiningEntryKind::DiningPlusTopUp);
    CHECK(e.wallet == DiningWallet::DiningPlus);
    CHECK(e.cents == 2500);
    CHECK(e.date == d(2027, 2, 1));
    REQUIRE(w.model.expenses().size() == 1);
    const Expense &x = w.model.expenses().at(0);
    CHECK(x.name == "Dining Plus");
    CHECK(x.category == "Dining points");
    CHECK(x.paidWith == ExpensePayment::Card);
    CHECK(x.date == d(2027, 2, 1));
    CHECK(x.amountCents.toString() == "2500");

    CHECK(w.controller.screen().totalSpending == "$25.00");
    CHECK(w.controller.homeScreen(kFeb2).weeks.total == "$25.00");
    CHECK(w.controller.spendingScreen(SpendingPeriod::Month, kFeb2).totalSpent == "$25.00");
}

TEST_CASE("entry forms give a balance update back, and an update changes it") {
    // Winter, 12.50 purchase Feb 1, then the wallet says 2,000.00 on Feb 1 (adjustment -604.50).
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 2, 1), 1250, "Benson");
    REQUIRE(w.controller.updateDiningBalance("2000.00", d(2027, 2, 1), false));
    const DiningEntryRow update = screenOf(w.model, kFeb2).recent.at(0);
    CHECK(update.title == "Balance update");

    const std::optional<DiningEntryForm> form = w.controller.diningEntryForm(update.row);
    REQUIRE(form.has_value());
    CHECK(form->type == DiningEntryType::BalanceUpdate);
    CHECK_FALSE(form->diningPlus);
    CHECK(form->date == d(2027, 2, 1));
    CHECK(form->amount.toDouble() == doctest::Approx(2000.0));
    CHECK_FALSE(w.controller.diningEntryForm(-1).has_value());
    CHECK_FALSE(w.controller.diningEntryForm(50).has_value());

    // Edit: a new number on a new date.
    REQUIRE(w.controller.updateDiningEntry(update.row, "1500.00", d(2027, 2, 2), QString(), false));
    CHECK(screenOf(w.model, kFeb2).pointsLeft == "1,500.00");
    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).date == d(2027, 2, 2));

    // A Resident update moved outside the quarter is refused and stays where it was.
    CHECK_FALSE(w.controller.updateDiningEntry(update.row, "1500.00", d(2027, 4, 1), QString(), false));
    CHECK(w.lastMessage() == "That date is outside your quarter.");
    CHECK(w.model.diningEntries().at(0).date == d(2027, 2, 2));
}

TEST_CASE("a purchase row has no entry form and is edited and deleted from its expense") {
    Wired w;
    addQuarter(w.model, winter());
    addPurchase(w.model, d(2027, 2, 1), 1250, "Benson");
    const int row = screenOf(w.model, kFeb2).recent.at(0).row;

    CHECK_FALSE(w.controller.diningEntryForm(row).has_value());
    CHECK_FALSE(w.controller.updateDiningEntry(row, "20.00", d(2027, 2, 3), "Benson", false));
    CHECK(w.lastMessage() == "Edit this purchase from its expense.");
    CHECK_FALSE(w.controller.requestDeleteDiningEntry(row));
    CHECK(w.lastMessage() == "Edit this purchase from its expense.");
    CHECK(w.display.deletions.empty());
    CHECK(w.model.expenses().size() == 1);
}

TEST_CASE("editing a top-up moves its linked expense to the new amount and date") {
    Wired w;
    addQuarter(w.model, winter());
    REQUIRE(w.controller.addDiningPlus("25.00", d(2027, 2, 1)));
    const int row = screenOf(w.model, kFeb2).recent.at(0).row;

    const std::optional<DiningEntryForm> form = w.controller.diningEntryForm(row);
    REQUIRE(form.has_value());
    CHECK(form->type == DiningEntryType::DiningPlusTopUp);
    CHECK(form->diningPlus);

    REQUIRE(w.controller.updateDiningEntry(row, "40.00", d(2027, 2, 5), QString(), true));
    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).cents == 4000);
    CHECK(w.model.diningEntries().at(0).date == d(2027, 2, 5));
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).amountCents.toString() == "4000");
    CHECK(w.model.expenses().at(0).date == d(2027, 2, 5));
    CHECK(w.model.expenses().at(0).name == "Dining Plus");
}

// ---- Deleting linked entries and expenses ---------------------------------------------

namespace {
// A winter quarter and one 25.00 top-up on Feb 1 with its expense; returns the entry's row.
int topUpWithExpense(Wired &w) {
    addQuarter(w.model, winter());
    REQUIRE(w.controller.addDiningPlus("25.00", d(2027, 2, 1)));
    w.clear();
    return screenOf(w.model, kFeb2).recent.at(0).row;
}
}  // namespace

TEST_CASE("deleting a linked top-up asks the linked question, and Delete both removes both in one save") {
    Stored s;
    addQuarter(s.model, winter());
    REQUIRE(s.controller.addDiningPlus("25.00", d(2027, 2, 1)));
    const int row = screenOf(s.model, kFeb2).recent.at(0).row;
    s.display.linked.clear();
    s.display.deletions.clear();

    CHECK(s.controller.requestDeleteDiningEntry(row));
    REQUIRE(s.display.linked.size() == 1);
    CHECK(s.display.linked.at(0).message == kLinkedEntryMessage);
    CHECK(s.display.linked.at(0).bothLabel == "Delete both");
    CHECK(s.display.linked.at(0).oneLabel == "Delete top-up only");
    CHECK(s.display.deletions.empty());

    CHECK(s.controller.resolveDelete(DeleteChoice::DeleteBoth));
    CHECK(s.model.diningEntries().isEmpty());
    CHECK(s.model.expenses().isEmpty());
    s.closeStore();
    const BudgetModel reloaded = reopen(s.tmp.path());
    CHECK(reloaded.diningEntries().isEmpty());
    CHECK(reloaded.expenses().isEmpty());
}

TEST_CASE("Delete top-up only removes the entry and leaves the expense") {
    Wired w;
    const int row = topUpWithExpense(w);
    REQUIRE(w.controller.requestDeleteDiningEntry(row));

    CHECK(w.controller.resolveDelete(DeleteChoice::Delete));
    CHECK(w.model.diningEntries().isEmpty());
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).name == "Dining Plus");
}

TEST_CASE("Cancel on the linked question deletes nothing") {
    Wired w;
    const int row = topUpWithExpense(w);
    REQUIRE(w.controller.requestDeleteDiningEntry(row));

    w.controller.resolveDelete(DeleteChoice::Cancel);
    CHECK(w.model.diningEntries().size() == 1);
    CHECK(w.model.expenses().size() == 1);
}

TEST_CASE("an entry with no linked expense asks the plain question") {
    Wired w;
    addQuarter(w.model, winter());
    // A balance update and a top-up with no expense next to it. The purchase is an expense now,
    // and the ledger lists it after both entries, so it is row 0 (newest on the same date).
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500);
    addAdjustment(w.model, DiningWallet::Resident, d(2027, 1, 20), -500);
    addPurchase(w.model, d(2027, 2, 1), 1250, "Benson");
    const auto rowTitled = [&](const QString &title) {
        for (const DiningEntryRow &r : screenOf(w.model, kFeb2).recent)
            if (r.title == title) return r.row;
        return -1;
    };

    // The balance update.
    CHECK(w.controller.requestDeleteDiningEntry(rowTitled("Balance update")));
    REQUIRE(w.display.deletions.size() == 1);
    CHECK(w.display.deletions.at(0) == "Delete this dining entry?");
    CHECK(w.display.linked.empty());
    CHECK(w.controller.resolveDelete(DeleteChoice::Delete));
    CHECK(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).kind == DiningEntryKind::DiningPlusTopUp);

    // The top-up with no expense next to it.
    w.clear();
    CHECK(w.controller.requestDeleteDiningEntry(rowTitled("Dining Plus added")));
    REQUIRE(w.display.deletions.size() == 1);
    CHECK(w.display.deletions.at(0) == "Delete this dining entry?");
    CHECK(w.display.linked.empty());
}

TEST_CASE("an expense that differs in date, amount, name or category is not linked") {
    struct Variant { const char *label; QString amount; QDate date; QString category; QString name; };
    const QVector<Variant> variants = {
        {"another amount", "25.01", d(2027, 2, 1), "Dining points", "Dining Plus"},
        {"another date", "25.00", d(2027, 2, 2), "Dining points", "Dining Plus"},
        {"another category", "25.00", d(2027, 2, 1), "Groceries", "Dining Plus"},
        {"another name", "25.00", d(2027, 2, 1), "Dining points", "Dining plus"},
    };
    for (const Variant &v : variants) {
        CAPTURE(v.label);
        Wired w;
        addQuarter(w.model, winter());
        addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500);
        addTopUpExpense(w.model, v.amount, v.date, QString(), v.category, v.name);
        w.clear();

        CHECK(w.controller.requestDeleteDiningEntry(screenOf(w.model, kFeb2).recent.at(0).row));
        CHECK(w.display.linked.empty());
        REQUIRE(w.display.deletions.size() == 1);
        CHECK(w.controller.resolveDelete(DeleteChoice::Cancel));

        CHECK(w.controller.requestDeleteExpense(0));
        CHECK(w.display.linked.empty());
        CHECK(w.display.deletions.size() == 2);
    }
}

TEST_CASE("deleting a linked expense asks the expense-side question; Delete both removes the entry too") {
    Wired w;
    topUpWithExpense(w);

    CHECK(w.controller.requestDeleteExpense(0));
    REQUIRE(w.display.linked.size() == 1);
    CHECK(w.display.linked.at(0).message == kLinkedExpenseMessage);
    CHECK(w.display.linked.at(0).bothLabel == "Delete both");
    CHECK(w.display.linked.at(0).oneLabel == "Delete expense only");
    CHECK(w.display.deletions.empty());

    CHECK(w.controller.resolveDelete(DeleteChoice::DeleteBoth));
    CHECK(w.model.expenses().isEmpty());
    CHECK(w.model.diningEntries().isEmpty());
}

TEST_CASE("Delete expense only removes the expense and keeps the Dining Plus entry") {
    Wired w;
    topUpWithExpense(w);
    REQUIRE(w.controller.requestDeleteExpense(0));

    CHECK(w.controller.resolveDelete(DeleteChoice::Delete));
    CHECK(w.model.expenses().isEmpty());
    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).kind == DiningEntryKind::DiningPlusTopUp);
}

TEST_CASE("two identical top-ups on one day link in order, so deleting the second expense keeps the first pair") {
    // Entries "first" and "second", expenses noted "first" and "second", all 25.00 on Feb 1.
    // The newest-first list shows the second expense in row 0 (same date: later first).
    Wired w;
    addQuarter(w.model, winter());
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500, "first");
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500, "second");
    addTopUpExpense(w.model, "25", d(2027, 2, 1), "first");
    addTopUpExpense(w.model, "25", d(2027, 2, 1), "second");

    REQUIRE(w.controller.requestDeleteExpense(0));
    REQUIRE(w.display.linked.size() == 1);
    CHECK(w.display.linked.at(0).message == kLinkedExpenseMessage);
    CHECK(w.controller.resolveDelete(DeleteChoice::DeleteBoth));

    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).place == "first");
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).note == "first");
}

TEST_CASE("deleting the first of two identical top-ups removes the first expense, not the second") {
    Wired w;
    addQuarter(w.model, winter());
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500, "first");
    addEntry(w.model, DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500, "second");
    addTopUpExpense(w.model, "25", d(2027, 2, 1), "first");
    addTopUpExpense(w.model, "25", d(2027, 2, 1), "second");
    const DiningScreen s = screenOf(w.model, kFeb2);
    REQUIRE(s.recent.size() == 2);

    REQUIRE(w.controller.requestDeleteDiningEntry(s.recent.at(1).row));  // the first entry
    REQUIRE(w.display.linked.size() == 1);
    CHECK(w.controller.resolveDelete(DeleteChoice::DeleteBoth));

    REQUIRE(w.model.diningEntries().size() == 1);
    CHECK(w.model.diningEntries().at(0).place == "second");
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses().at(0).note == "second");
}

// ---- Deleting everything --------------------------------------------------------------

TEST_CASE("deleteAllData clears quarters, entries and the hidden flag, in memory and in the file") {
    Stored s;
    addQuarter(s.model, winter());
    addPurchase(s.model, d(2027, 2, 1), 1250, "Benson");
    REQUIRE(s.controller.addDiningPlus("25.00", d(2027, 2, 1)));
    REQUIRE(s.controller.updateDiningBalance("2000.00", d(2027, 2, 1), false));
    REQUIRE(s.controller.setDiningCardHidden(true));
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_quarters") == 1);
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 1);  // the top-up
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 1);
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'dining_points'") == 1);

    QString error;
    REQUIRE_MESSAGE(s.controller.deleteAllData(&error), error.toStdString());

    CHECK(s.model.diningQuarters().isEmpty());
    CHECK(s.model.diningEntries().isEmpty());
    CHECK_FALSE(s.model.diningCardHidden());
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_quarters") == 0);
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 0);
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 0);
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'dining_points'") == 0);
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM app_settings WHERE key = 'dining_card_hidden'") == 0);
    s.closeStore();
    const BudgetModel reloaded = reopen(s.tmp.path());
    CHECK(reloaded.diningQuarters().isEmpty());
    CHECK_FALSE(reloaded.diningCardHidden());
}

TEST_CASE("the next-term button after a Law Fall semester names the Law Spring semester") {
    // Law Fall 2026 semester runs Aug 17 to Dec 18. On Dec 19 it has ended, and the next Law term
    // is the preset "Spring 2027 semester" (Jan 11 to May 19), not the quarter preset Winter 2027
    // (Jan 4), which a Law plan does not follow.
    Wired w;
    addQuarter(w.model, makeQuarter("Fall 2026 semester", d(2026, 8, 17), d(2026, 12, 18), 50400, "Law"));
    const DiningScreen s = screenOf(w.model, d(2026, 12, 19));

    CHECK(s.nextQuarter == "Set up Spring 2027 semester");
    CHECK_FALSE(s.nextQuarter.contains("Winter"));
}
