// The dining points rules the Model enforces: BudgetModel's quarter and entry calls. What a
// quarter or entry must satisfy, what each rejection leaves behind, the order of the lists,
// trimmed names and places, bad indexes, and the Home card's hidden flag. Built from
// docs/plans/dining-points.md "Lane build spec" (Model). The pace math lives in
// test_dining_points.cpp; saved files in test_dining_store.cpp.
#include "doctest.h"

#include "BudgetModel.h"
#include "DiningPoints.h"

#include <QDate>
#include <QString>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

DiningQuarter quarter(const QString &name = QStringLiteral("Winter 2027"),
                      const QDate &start = QDate(2027, 1, 4), const QDate &end = QDate(2027, 3, 19),
                      qint64 starting = 261700, qint64 carried = 0, qint64 setAside = 0,
                      const QString &plan = QStringLiteral("Preferred")) {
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

DiningEntry entry(DiningWallet wallet, DiningEntryKind kind, const QDate &date, qint64 cents,
                  const QString &place = QString()) {
    DiningEntry e;
    e.wallet = wallet;
    e.kind = kind;
    e.date = date;
    e.cents = cents;
    e.place = place;
    return e;
}

// Purchases and balance updates are no longer added to the model by hand (they are expenses paid
// with Dining points and adjustments now), so the entry helpers here use Dining Plus top-ups.
DiningEntry purchase(qint64 cents, const QString &place = QString(),
                     const QDate &date = QDate(2027, 2, 1)) {
    return entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, date, cents, place);
}

// A quarter the model must refuse, with the model left as it was.
void checkQuarterRejected(const DiningQuarter &q) {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter(QStringLiteral("Fall 2026"), d(2026, 9, 21), d(2026, 12, 11))));
    QString error;
    CHECK_FALSE(model.addDiningQuarter(q, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.diningQuarters().size() == 1);
}

void checkEntryRejected(const DiningEntry &e) {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(purchase(500, QStringLiteral("Benson"))));
    QString error;
    CHECK_FALSE(model.addDiningEntry(e, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.diningEntries().size() == 1);
}
}  // namespace

// ---- Quarters -------------------------------------------------------------------------

TEST_CASE("a good quarter is stored with every field, and a new model has none") {
    BudgetModel model;
    CHECK(model.diningQuarters().isEmpty());
    CHECK(model.diningEntries().isEmpty());

    QString error;
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 4000, 15000), &error));

    REQUIRE(model.diningQuarters().size() == 1);
    const DiningQuarter &q = model.diningQuarters().at(0);
    CHECK(q.name == "Winter 2027");
    CHECK(q.plan == "Preferred");
    CHECK(q.start == d(2027, 1, 4));
    CHECK(q.end == d(2027, 3, 19));
    CHECK(q.startingCents == 261700);
    CHECK(q.carriedCents == 4000);
    CHECK(q.setAsideCents == 15000);
}

TEST_CASE("a quarter's name is stored trimmed; empty, spaces only and 41 characters are rejected") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("  Winter 2027  ")));
    CHECK(model.diningQuarters().at(0).name == "Winter 2027");

    checkQuarterRejected(quarter(""));
    checkQuarterRejected(quarter("   "));
    checkQuarterRejected(quarter(QString(41, 'a')));

    BudgetModel forty;
    REQUIRE(forty.addDiningQuarter(quarter(QString(40, 'a'))));
    CHECK(forty.diningQuarters().at(0).name.size() == 40);
}

TEST_CASE("only the seven plans are accepted") {
    for (const char *plan : {"Preferred", "Basic", "Junior/Senior", "Apartment", "Grad", "Law", "Custom"}) {
        CAPTURE(plan);
        BudgetModel model;
        QString error;
        CHECK_MESSAGE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 0, 0, plan), &error),
                      error.toStdString());
    }
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 0, 0, "Gold"));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 0, 0, ""));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 0, 0, "preferred"));
}

TEST_CASE("a quarter needs two valid dates, with the end on or after the start") {
    checkQuarterRejected(quarter("Winter 2027", QDate(), d(2027, 3, 19)));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), QDate()));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 3, 19), d(2027, 1, 4)));

    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("One day", d(2027, 1, 4), d(2027, 1, 4))));  // end == start is fine
}

TEST_CASE("negative starting, carried or set-aside points are rejected, zero is fine") {
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), -1));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, -1));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 0, -1));

    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 0, 0, 0)));
}

TEST_CASE("carried points are capped at 10000 cents, and 10000 itself is accepted") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 10000)));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 10001));
}

TEST_CASE("points set aside may equal starting plus carried but not exceed it") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 33600, 4000, 37600, "Apartment")));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 33600, 4000, 37601, "Apartment"));
    checkQuarterRejected(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 33600, 0, 33601, "Apartment"));
}

TEST_CASE("quarters that share even one day are rejected; the day after is fine") {
    // Fall 2026 is already in the model for these (see checkQuarterRejected): Sep 21 to Dec 11.
    checkQuarterRejected(quarter("Late", d(2026, 12, 11), d(2027, 1, 4)));  // starts on its last day
    checkQuarterRejected(quarter("Early", d(2026, 8, 1), d(2026, 9, 21)));  // ends on its first day
    checkQuarterRejected(quarter("Around", d(2026, 8, 1), d(2027, 1, 1)));  // holds it
    checkQuarterRejected(quarter("Inside", d(2026, 10, 1), d(2026, 10, 2)));  // inside it

    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Fall 2026", d(2026, 9, 21), d(2026, 12, 11))));
    CHECK(model.addDiningQuarter(quarter("After", d(2026, 12, 12), d(2027, 3, 19))));
    CHECK(model.addDiningQuarter(quarter("Before", d(2026, 8, 1), d(2026, 9, 20))));
    CHECK(model.diningQuarters().size() == 3);
}

TEST_CASE("quarters stay in the order they were added, not date order") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Spring 2027", d(2027, 3, 30), d(2027, 6, 10))));
    REQUIRE(model.addDiningQuarter(quarter("Fall 2026", d(2026, 9, 21), d(2026, 12, 11))));
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19))));

    REQUIRE(model.diningQuarters().size() == 3);
    CHECK(model.diningQuarters().at(0).name == "Spring 2027");
    CHECK(model.diningQuarters().at(1).name == "Fall 2026");
    CHECK(model.diningQuarters().at(2).name == "Winter 2027");
}

TEST_CASE("updating a quarter replaces it, ignores itself for overlap, and applies every rule") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19))));
    REQUIRE(model.addDiningQuarter(quarter("Spring 2027", d(2027, 3, 30), d(2027, 6, 10))));

    // The same dates again: it overlaps only itself.
    QString error;
    REQUIRE(model.updateDiningQuarter(0, quarter("  Winter 2027 (edited)  ", d(2027, 1, 4), d(2027, 3, 19), 223700, 0, 0, "Basic"), &error));
    CHECK(model.diningQuarters().at(0).name == "Winter 2027 (edited)");
    CHECK(model.diningQuarters().at(0).plan == "Basic");
    CHECK(model.diningQuarters().at(0).startingCents == 223700);

    // Stretching into the next quarter is refused, and the old values stay.
    CHECK_FALSE(model.updateDiningQuarter(0, quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 30)), &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.diningQuarters().at(0).name == "Winter 2027 (edited)");
    CHECK(model.diningQuarters().at(0).end == d(2027, 3, 19));
    // One day short of it is fine.
    CHECK(model.updateDiningQuarter(0, quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 29))));

    // The other rules apply to an update as well.
    CHECK_FALSE(model.updateDiningQuarter(1, quarter("Spring 2027", d(2027, 6, 10), d(2027, 3, 30))));
    CHECK_FALSE(model.updateDiningQuarter(1, quarter("Spring 2027", d(2027, 3, 30), d(2027, 6, 10), 261700, 10001)));
    CHECK_FALSE(model.updateDiningQuarter(1, quarter("", d(2027, 3, 30), d(2027, 6, 10))));
    CHECK(model.diningQuarters().at(1).name == "Spring 2027");
}

// ---- Entries --------------------------------------------------------------------------

TEST_CASE("a good entry is stored with every field") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addDiningEntry(entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 450, "The Cellar Market"), &error));

    REQUIRE(model.diningEntries().size() == 1);
    const DiningEntry &e = model.diningEntries().at(0);
    CHECK(e.wallet == DiningWallet::DiningPlus);
    CHECK(e.kind == DiningEntryKind::DiningPlusTopUp);
    CHECK(e.date == d(2027, 2, 1));
    CHECK(e.cents == 450);
    CHECK(e.place == "The Cellar Market");
}

TEST_CASE("an entry with an invalid date, a negative top-up, or a zero top-up is rejected") {
    checkEntryRejected(entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, QDate(), 500));
    checkEntryRejected(entry(DiningWallet::Resident, DiningEntryKind::Adjustment, QDate(), 500));
    checkEntryRejected(entry(DiningWallet::DiningPlus, DiningEntryKind::Adjustment, QDate(), -500));
    checkEntryRejected(entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), -1));
    checkEntryRejected(entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 0));
}

TEST_CASE("an adjustment may be negative, zero or positive, on either wallet") {
    BudgetModel model;
    for (const DiningWallet wallet : {DiningWallet::Resident, DiningWallet::DiningPlus})
        for (const qint64 cents : {qint64(-1), qint64(0), qint64(1)})
            CHECK(model.addDiningEntry(entry(wallet, DiningEntryKind::Adjustment, d(2027, 2, 1), cents)));
    CHECK(model.diningEntries().size() == 6);
}

TEST_CASE("a Dining Plus top-up must be in the Dining Plus wallet") {
    checkEntryRejected(entry(DiningWallet::Resident, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500));

    BudgetModel model;
    CHECK(model.addDiningEntry(entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 2500)));
}

TEST_CASE("a place is stored trimmed; 40 characters pass and 41 are rejected") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(purchase(500, "  Benson  ")));
    CHECK(model.diningEntries().at(0).place == "Benson");

    REQUIRE(model.addDiningEntry(purchase(500, QString(40, 'p'))));
    CHECK(model.diningEntries().at(1).place.size() == 40);

    // The 40 count is after trimming.
    REQUIRE(model.addDiningEntry(purchase(500, "   " + QString(40, 'q') + "   ")));
    CHECK(model.diningEntries().at(2).place == QString(40, 'q'));

    checkEntryRejected(purchase(500, QString(41, 'p')));
    checkEntryRejected(purchase(500, "  " + QString(41, 'p')));
}

TEST_CASE("a place of only spaces is stored empty, and so is no place") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(purchase(500, "     ")));
    REQUIRE(model.addDiningEntry(purchase(500, QString())));
    CHECK(model.diningEntries().at(0).place.isEmpty());
    CHECK(model.diningEntries().at(1).place.isEmpty());
}

TEST_CASE("entries are not checked against any quarter's dates") {
    BudgetModel model;
    // No quarter at all.
    CHECK(model.addDiningEntry(purchase(500, "Benson", d(2031, 5, 5))));

    REQUIRE(model.addDiningQuarter(quarter()));
    CHECK(model.addDiningEntry(purchase(500, "Benson", d(2027, 1, 3))));  // the day before it starts
    CHECK(model.addDiningEntry(purchase(500, "Benson", d(2027, 3, 20))));  // the day after it ends
    CHECK(model.diningEntries().size() == 3);
}

TEST_CASE("add, replace and remove keep the entries in list order") {
    BudgetModel model;
    // Dated out of order on purpose: the model keeps the order they were added in.
    REQUIRE(model.addDiningEntry(purchase(100, "A", d(2027, 2, 3))));
    REQUIRE(model.addDiningEntry(purchase(200, "B", d(2027, 2, 1))));
    REQUIRE(model.addDiningEntry(purchase(300, "C", d(2027, 2, 2))));
    REQUIRE(model.diningEntries().size() == 3);
    CHECK(model.diningEntries().at(0).place == "A");
    CHECK(model.diningEntries().at(1).place == "B");
    CHECK(model.diningEntries().at(2).place == "C");

    QString error;
    REQUIRE(model.replaceDiningEntry(1, purchase(250, "  B2  ", d(2027, 2, 9)), &error));
    REQUIRE(model.diningEntries().size() == 3);
    CHECK(model.diningEntries().at(0).place == "A");
    CHECK(model.diningEntries().at(1).place == "B2");
    CHECK(model.diningEntries().at(1).cents == 250);
    CHECK(model.diningEntries().at(1).date == d(2027, 2, 9));
    CHECK(model.diningEntries().at(2).place == "C");

    REQUIRE(model.removeDiningEntry(0, &error));
    REQUIRE(model.diningEntries().size() == 2);
    CHECK(model.diningEntries().at(0).place == "B2");
    CHECK(model.diningEntries().at(1).place == "C");
}

TEST_CASE("a replacement that breaks a rule is refused and the old entry stays") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(purchase(500, "Benson")));

    QString error;
    CHECK_FALSE(model.replaceDiningEntry(0, purchase(0, "Benson"), &error));
    CHECK_FALSE(error.isEmpty());
    CHECK_FALSE(model.replaceDiningEntry(0, purchase(500, QString(41, 'x'))));
    CHECK_FALSE(model.replaceDiningEntry(0, entry(DiningWallet::Resident, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 1), 500)));
    CHECK_FALSE(model.replaceDiningEntry(0, entry(DiningWallet::Resident, DiningEntryKind::Adjustment, QDate(), 500)));

    REQUIRE(model.diningEntries().size() == 1);
    CHECK(model.diningEntries().at(0).cents == 500);
    CHECK(model.diningEntries().at(0).place == "Benson");
}

TEST_CASE("a bad index is rejected with an error and changes nothing") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(quarter()));
    REQUIRE(model.addDiningEntry(purchase(500, "Benson")));

    for (const qsizetype index : {qsizetype(-1), qsizetype(1), qsizetype(50)}) {
        CAPTURE(index);
        QString error;
        CHECK_FALSE(model.replaceDiningEntry(index, purchase(100), &error));
        CHECK_FALSE(error.isEmpty());
        error.clear();
        CHECK_FALSE(model.removeDiningEntry(index, &error));
        CHECK_FALSE(error.isEmpty());
        error.clear();
        CHECK_FALSE(model.updateDiningQuarter(index, quarter("Other", d(2028, 1, 4), d(2028, 3, 19)), &error));
        CHECK_FALSE(error.isEmpty());
    }
    CHECK(model.diningEntries().size() == 1);
    CHECK(model.diningEntries().at(0).place == "Benson");
    REQUIRE(model.diningQuarters().size() == 1);
    CHECK(model.diningQuarters().at(0).name == "Winter 2027");

    BudgetModel empty;
    QString error;
    CHECK_FALSE(empty.removeDiningEntry(0, &error));
    CHECK_FALSE(error.isEmpty());
}

// ---- The Home card's flag -------------------------------------------------------------

TEST_CASE("the dining card is shown by default and the flag can be set and cleared") {
    BudgetModel model;
    CHECK_FALSE(model.diningCardHidden());
    model.setDiningCardHidden(true);
    CHECK(model.diningCardHidden());
    model.setDiningCardHidden(false);
    CHECK_FALSE(model.diningCardHidden());
}
