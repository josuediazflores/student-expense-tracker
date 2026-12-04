// Logging dining points from the + button, the pure math and the Model side. Built from
// docs/plans/dining-log.md (Rules 1-6, Interfaces): the Adjustment entry kind, rule 10's
// diningUpdatesAsAdjustments, an expense's Paid with, countsAsSpending, setExpensePayment,
// the whole-cent rule, the entry refusals, and diningLedger. Saved files: test_dining_log_store.cpp.
#include "doctest.h"

#include "BudgetModel.h"
#include "DiningPoints.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }
QDate jan(int day) { return QDate(2027, 1, day); }

const QString kWholeCents = QStringLiteral("Dining points use whole cents, like 12.50.");
const QString kUseExpenses = QStringLiteral("Log points purchases as expenses paid with Dining points.");

// Winter 2027: Jan 4 to Mar 19, with 1000.00 points to start.
DiningQuarter winter(qint64 starting = 100000, qint64 carried = 0) {
    DiningQuarter q;
    q.name = QStringLiteral("Winter 2027");
    q.plan = QStringLiteral("Preferred");
    q.start = d(2027, 1, 4);
    q.end = d(2027, 3, 19);
    q.startingCents = starting;
    q.carriedCents = carried;
    return q;
}

DiningQuarter spring(qint64 starting) {
    DiningQuarter q;
    q.name = QStringLiteral("Spring 2027");
    q.plan = QStringLiteral("Preferred");
    q.start = d(2027, 3, 30);
    q.end = d(2027, 6, 10);
    q.startingCents = starting;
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
DiningEntry buy(const QDate &date, qint64 cents) {
    return entry(DiningWallet::Resident, DiningEntryKind::Purchase, date, cents);
}
DiningEntry setTo(const QDate &date, qint64 cents) {
    return entry(DiningWallet::Resident, DiningEntryKind::BalanceUpdate, date, cents);
}
DiningEntry adjust(const QDate &date, qint64 cents) {
    return entry(DiningWallet::Resident, DiningEntryKind::Adjustment, date, cents);
}
DiningEntry plusBuy(const QDate &date, qint64 cents) {
    return entry(DiningWallet::DiningPlus, DiningEntryKind::Purchase, date, cents);
}
DiningEntry plusSetTo(const QDate &date, qint64 cents) {
    return entry(DiningWallet::DiningPlus, DiningEntryKind::BalanceUpdate, date, cents);
}
DiningEntry plusAdjust(const QDate &date, qint64 cents) {
    return entry(DiningWallet::DiningPlus, DiningEntryKind::Adjustment, date, cents);
}
DiningEntry topUp(const QDate &date, qint64 cents) {
    return entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, date, cents);
}

using Entries = QVector<DiningEntry>;

void checkSame(const DiningEntry &a, const DiningEntry &b) {
    CHECK(a.wallet == b.wallet);
    CHECK(a.kind == b.kind);
    CHECK(a.date == b.date);
    CHECK(a.cents == b.cents);
    CHECK(a.place == b.place);
}

// A model with a 1000.00 budget so remainingBudgetCents() is easy to read.
BudgetModel modelWithBudget() {
    BudgetModel model;
    REQUIRE(model.addBudget({"Dining points", 100000, d(2027, 1, 1), d(2027, 3, 31)}));
    return model;
}
}  // namespace

// ---- An adjustment moves the balances by its signed cents ------------------------------

TEST_CASE("a Resident adjustment moves diningBalanceCents by its signed cents from its day on") {
    const DiningQuarter q = winter();  // 1000.00 opening
    const Entries entries{adjust(jan(8), -8750)};
    CHECK(diningBalanceCents(q, entries, jan(7)) == 100000);
    CHECK(diningBalanceCents(q, entries, jan(8)) == 91250);
    CHECK(diningBalanceCents(q, entries, jan(20)) == 91250);

    CHECK(diningBalanceCents(q, Entries{adjust(jan(8), 2500)}, jan(8)) == 102500);  // positive
    CHECK(diningBalanceCents(q, Entries{adjust(jan(8), 0)}, jan(8)) == 100000);     // zero
}

TEST_CASE("an adjustment stacks with purchases and with another adjustment") {
    const DiningQuarter q = winter();
    const Entries entries{buy(jan(5), 1250), adjust(jan(8), -8750), adjust(jan(9), 500)};
    CHECK(diningBalanceCents(q, entries, jan(5)) == 98750);
    CHECK(diningBalanceCents(q, entries, jan(8)) == 90000);
    CHECK(diningBalanceCents(q, entries, jan(9)) == 90500);
}

TEST_CASE("a Resident adjustment dated outside the quarter does not move its balance") {
    const DiningQuarter q = winter();
    CHECK(diningBalanceCents(q, Entries{adjust(d(2026, 12, 31), -5000)}, jan(10)) == 100000);
    CHECK(diningBalanceCents(q, Entries{adjust(d(2027, 3, 20), -5000)}, d(2027, 3, 25)) == 100000);
}

TEST_CASE("a Dining Plus adjustment moves diningPlusBalanceCents and a Resident one does not") {
    const Entries entries{topUp(jan(5), 5000), plusAdjust(jan(7), -500), adjust(jan(7), -9999)};
    CHECK(diningPlusBalanceCents(entries, jan(6)) == 5000);
    CHECK(diningPlusBalanceCents(entries, jan(7)) == 4500);
    CHECK(diningPlusBalanceCents(Entries{plusAdjust(jan(7), 700)}, jan(7)) == 700);
    CHECK(diningPlusBalanceCents(Entries{plusAdjust(jan(7), 0), topUp(jan(5), 5000)}, jan(7)) == 5000);
    // And a Dining Plus adjustment does not touch the Resident balance.
    CHECK(diningBalanceCents(winter(), Entries{plusAdjust(jan(7), -500)}, jan(7)) == 100000);
}

TEST_CASE("diningPace reads an adjustment into the balance and every day of the daily balances") {
    const DiningQuarter q = winter();
    const Entries entries{buy(jan(5), 1250), adjust(jan(8), -8750)};
    const DiningPace pace = diningPace(q, entries, jan(8));
    CHECK(pace.balanceCents == 90000);
    REQUIRE(pace.dailyBalanceCents.size() == 5);  // Jan 4 to Jan 8
    CHECK(pace.dailyBalanceCents.at(0) == 100000);
    CHECK(pace.dailyBalanceCents.at(1) == 98750);
    CHECK(pace.dailyBalanceCents.at(3) == 98750);
    CHECK(pace.dailyBalanceCents.at(4) == 90000);
}

TEST_CASE("diningUnloggedCents is the size of a negative Resident adjustment and 0 otherwise") {
    const DiningQuarter q = winter();
    const Entries entries{adjust(jan(8), -8750),       // counts: 87.50 unlogged
                          adjust(jan(9), 300),         // a gain
                          adjust(jan(10), 0),          // no change
                          plusAdjust(jan(11), -4000),  // Dining Plus has no unlogged amount
                          adjust(d(2026, 12, 1), -500)};  // outside the quarter
    const QVector<qint64> unlogged = diningUnloggedCents(q, entries);
    REQUIRE(unlogged.size() == 5);
    CHECK(unlogged.at(0) == 8750);
    CHECK(unlogged.at(1) == 0);
    CHECK(unlogged.at(2) == 0);
    CHECK(unlogged.at(3) == 0);
    CHECK(unlogged.at(4) == 0);
}

// ---- diningUpdatesAsAdjustments: rule 10's worked examples -----------------------------

TEST_CASE("an update after a purchase becomes the change from the balance before it") {
    // 1000.00 opening, a 12.50 purchase on day 2, then 900.00 typed on day 5: 987.50 -> 900.00.
    const Entries entries{buy(jan(5), 1250), setTo(jan(8), 90000)};
    const Entries out = diningUpdatesAsAdjustments({winter()}, entries);
    REQUIRE(out.size() == 2);
    checkSame(out.at(0), entries.at(0));
    CHECK(out.at(1).kind == DiningEntryKind::Adjustment);
    CHECK(out.at(1).wallet == DiningWallet::Resident);
    CHECK(out.at(1).date == jan(8));
    CHECK(out.at(1).cents == -8750);
}

TEST_CASE("an update before any purchase is measured against the opening points") {
    const Entries entries{setTo(jan(5), 95000), buy(jan(6), 1000)};
    const Entries out = diningUpdatesAsAdjustments({winter(100000, 5000)}, entries);  // 1050.00 opening
    REQUIRE(out.size() == 2);
    CHECK(out.at(0).kind == DiningEntryKind::Adjustment);
    CHECK(out.at(0).cents == -10000);  // 950.00 - 1050.00
    checkSame(out.at(1), entries.at(1));
}

TEST_CASE("a later update is measured against the earlier update, not the purchases it replaced") {
    const Entries entries{buy(jan(5), 1250), setTo(jan(8), 90000), setTo(jan(10), 80000)};
    const Entries out = diningUpdatesAsAdjustments({winter()}, entries);
    REQUIRE(out.size() == 3);
    CHECK(out.at(1).cents == -8750);
    CHECK(out.at(2).kind == DiningEntryKind::Adjustment);
    CHECK(out.at(2).cents == -10000);  // 900.00 -> 800.00
}

TEST_CASE("a Resident update is measured in the quarter that holds its date") {
    const Entries entries{setTo(d(2027, 4, 5), 120000)};
    const Entries out = diningUpdatesAsAdjustments({winter(100000), spring(123000)}, entries);
    REQUIRE(out.size() == 1);
    CHECK(out.at(0).cents == -3000);  // 1200.00 against Spring's 1230.00, not Winter's 1000.00
}

TEST_CASE("an update dated outside every quarter becomes an adjustment of 0") {
    const Entries entries{setTo(d(2026, 6, 1), 12345), setTo(d(2027, 3, 25), 777)};  // before, between
    const Entries out = diningUpdatesAsAdjustments({winter(), spring(123000)}, entries);
    REQUIRE(out.size() == 2);
    for (const DiningEntry &e : out) {
        CHECK(e.kind == DiningEntryKind::Adjustment);
        CHECK(e.wallet == DiningWallet::Resident);
        CHECK(e.cents == 0);
    }
    CHECK(out.at(0).date == d(2026, 6, 1));
    CHECK(out.at(1).date == d(2027, 3, 25));
    // With no quarter saved at all, the same.
    const Entries none = diningUpdatesAsAdjustments({}, Entries{setTo(jan(8), 500)});
    REQUIRE(none.size() == 1);
    CHECK(none.at(0).kind == DiningEntryKind::Adjustment);
    CHECK(none.at(0).cents == 0);
}

TEST_CASE("a Dining Plus update is measured against top-ups minus Dining Plus purchases") {
    // Top-up 50.00, purchase 10.00, then 35.00 typed: 40.00 -> 35.00.
    const Entries entries{topUp(jan(5), 5000), plusBuy(jan(6), 1000), plusSetTo(jan(7), 3500)};
    const Entries out = diningUpdatesAsAdjustments({winter()}, entries);
    REQUIRE(out.size() == 3);
    checkSame(out.at(0), entries.at(0));
    checkSame(out.at(1), entries.at(1));
    CHECK(out.at(2).kind == DiningEntryKind::Adjustment);
    CHECK(out.at(2).wallet == DiningWallet::DiningPlus);
    CHECK(out.at(2).date == jan(7));
    CHECK(out.at(2).cents == -500);
}

TEST_CASE("a Dining Plus update does not need any quarter, and Resident entries do not leak into it") {
    const Entries entries{topUp(jan(5), 5000), buy(jan(6), 99999), plusBuy(jan(6), 1000), plusSetTo(jan(7), 3500)};
    const Entries out = diningUpdatesAsAdjustments({}, entries);
    REQUIRE(out.size() == 4);
    CHECK(out.at(3).kind == DiningEntryKind::Adjustment);
    CHECK(out.at(3).cents == -500);
}

TEST_CASE("entries that are not updates come back unchanged, with the same size and order") {
    const Entries entries{buy(jan(5), 1250),     topUp(jan(6), 2500),         setTo(jan(8), 90000),
                          plusBuy(jan(9), 450),  adjust(jan(10), -300),       plusAdjust(jan(11), 200),
                          entry(DiningWallet::Resident, DiningEntryKind::Purchase, jan(12), 99, "Benson")};
    const Entries out = diningUpdatesAsAdjustments({winter()}, entries);
    REQUIRE(out.size() == entries.size());
    for (qsizetype i = 0; i < entries.size(); ++i) {
        CAPTURE(i);
        if (i == 2) {
            CHECK(out.at(i).kind == DiningEntryKind::Adjustment);
            CHECK(out.at(i).date == entries.at(i).date);
        } else {
            checkSame(out.at(i), entries.at(i));
        }
    }
    CHECK(diningUpdatesAsAdjustments({winter()}, Entries{}).isEmpty());
}

// ---- Paid with on an expense -------------------------------------------------------------

TEST_CASE("countsAsSpending is true only for an expense paid by card or cash") {
    Expense expense;
    CHECK(expense.paidWith == ExpensePayment::Card);  // the default
    CHECK(countsAsSpending(expense));
    expense.paidWith = ExpensePayment::DiningPoints;
    CHECK_FALSE(countsAsSpending(expense));
    expense.paidWith = ExpensePayment::DiningPlus;
    CHECK_FALSE(countsAsSpending(expense));
}

TEST_CASE("a new expense is paid by card, and the add overloads keep it that way") {
    BudgetModel model;
    REQUIRE(model.addExpense("12.50"));
    REQUIRE(model.addExpense("3", d(2027, 2, 1), "Dining points", QStringList{"lunch"}, "Benson", "note"));
    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(1).paidWith == ExpensePayment::Card);
}

TEST_CASE("paying with Dining points takes the expense out of total spending and puts it back with Card") {
    BudgetModel model = modelWithBudget();
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    REQUIRE(model.addExpense("7.00", d(2027, 2, 2), "Dining points"));
    CHECK(model.totalSpendingCents() == 1950);
    CHECK(model.remainingBudgetCents() == 98050);

    QString error;
    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints, &error));
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    CHECK(model.totalSpendingCents() == 700);
    CHECK(model.remainingBudgetCents() == 99300);  // up by exactly the 12.50

    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPlus, &error));
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::DiningPlus);
    CHECK(model.totalSpendingCents() == 700);  // switching between the two prepaid kinds changes nothing

    REQUIRE(model.setExpensePayment(0, ExpensePayment::Card, &error));
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(model.totalSpendingCents() == 1950);
    CHECK(model.remainingBudgetCents() == 98050);
}

TEST_CASE("setting the same payment twice does not count the expense twice") {
    BudgetModel model = modelWithBudget();
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
    CHECK(model.totalSpendingCents() == 0);
    REQUIRE(model.setExpensePayment(0, ExpensePayment::Card));
    REQUIRE(model.setExpensePayment(0, ExpensePayment::Card));
    CHECK(model.totalSpendingCents() == 1250);
}

TEST_CASE("setExpensePayment refuses a bad index and changes nothing") {
    BudgetModel model = modelWithBudget();
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    for (const qsizetype index : {qsizetype(-1), qsizetype(1), qsizetype(40)}) {
        CAPTURE(index);
        QString error;
        CHECK_FALSE(model.setExpensePayment(index, ExpensePayment::DiningPoints, &error));
        CHECK_FALSE(error.isEmpty());
    }
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(model.totalSpendingCents() == 1250);
}

TEST_CASE("replaceExpense keeps an expense's Paid with and the total follows the new amount") {
    BudgetModel model = modelWithBudget();
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    REQUIRE(model.addExpense("4.00", d(2027, 2, 2), "Dining points"));
    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPlus));

    QString error;
    REQUIRE(model.replaceExpense(0, "20.00", d(2027, 2, 5), "Dining points", &error));
    REQUIRE(model.replaceExpense(1, "6.00", d(2027, 2, 6), "Dining points", QStringList{"x"}, "Cellar", "n", &error));
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    CHECK(model.expenses().at(1).paidWith == ExpensePayment::DiningPlus);
    CHECK(model.expenses().at(0).amountCents == 2000);
    CHECK(model.totalSpendingCents() == 0);

    // A card expense replaced stays a card expense and the total moves.
    REQUIRE(model.addExpense("1.00", d(2027, 2, 7), "Food"));
    REQUIRE(model.replaceExpense(2, "2.50", d(2027, 2, 7), "Food"));
    CHECK(model.expenses().at(2).paidWith == ExpensePayment::Card);
    CHECK(model.totalSpendingCents() == 250);
}

TEST_CASE("removing a prepaid expense leaves total spending alone, removing a card one lowers it") {
    BudgetModel model = modelWithBudget();
    REQUIRE(model.addExpense("10.00", d(2027, 2, 1), "Food"));
    REQUIRE(model.addExpense("12.50", d(2027, 2, 2), "Dining points"));
    REQUIRE(model.addExpense("4.50", d(2027, 2, 3), "Dining points"));
    REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(2, ExpensePayment::DiningPlus));
    CHECK(model.totalSpendingCents() == 1000);

    QString error;
    REQUIRE(model.removeExpense(1, &error));  // paid with Dining points
    CHECK(model.totalSpendingCents() == 1000);
    REQUIRE(model.removeExpense(1, &error));  // paid with Dining Plus
    CHECK(model.totalSpendingCents() == 1000);
    REQUIRE(model.removeExpense(0, &error));  // the card expense
    CHECK(model.totalSpendingCents() == 0);
    CHECK(model.expenses().isEmpty());
}

TEST_CASE("total spending always equals the sum of the card expenses") {
    BudgetModel model;
    REQUIRE(model.addExpense("1.10", d(2027, 2, 1)));
    REQUIRE(model.addExpense("2.20", d(2027, 2, 2)));
    REQUIRE(model.addExpense("3.30", d(2027, 2, 3)));
    REQUIRE(model.addExpense("4.40", d(2027, 2, 4)));
    REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(3, ExpensePayment::DiningPlus));
    CHECK(model.totalSpendingCents() == 440);  // 1.10 + 3.30
    REQUIRE(model.setExpensePayment(1, ExpensePayment::Card));
    CHECK(model.totalSpendingCents() == 660);
}

// ---- Whole cents -------------------------------------------------------------------------

TEST_CASE("a fraction of a cent is refused with Dining points or Dining Plus, and Card keeps it") {
    for (const ExpensePayment payment : {ExpensePayment::DiningPoints, ExpensePayment::DiningPlus}) {
        BudgetModel model;
        REQUIRE(model.addExpense("12.345", d(2027, 2, 1), "Dining points"));  // card keeps 12.345
        CHECK(model.totalSpendingCents().toString() == QStringLiteral("1234.5"));

        QString error;
        CHECK_FALSE(model.setExpensePayment(0, payment, &error));
        CHECK(error == kWholeCents);
        CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
        CHECK(model.totalSpendingCents().toString() == QStringLiteral("1234.5"));

        error.clear();
        CHECK(model.setExpensePayment(0, ExpensePayment::Card, &error));  // Card is always fine
    }
}

TEST_CASE("a whole-cent amount such as 12.50 or 12.5 is accepted with Dining points") {
    BudgetModel model;
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    REQUIRE(model.addExpense("12.5", d(2027, 2, 2), "Dining points"));
    REQUIRE(model.addExpense("12", d(2027, 2, 3), "Dining points"));
    QString error;
    CHECK(model.setExpensePayment(0, ExpensePayment::DiningPoints, &error));
    CHECK(model.setExpensePayment(1, ExpensePayment::DiningPlus, &error));
    CHECK(model.setExpensePayment(2, ExpensePayment::DiningPoints, &error));
}

TEST_CASE("replacing a prepaid expense with a fraction of a cent is refused and the expense stays") {
    for (const ExpensePayment payment : {ExpensePayment::DiningPoints, ExpensePayment::DiningPlus}) {
        BudgetModel model;
        REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
        REQUIRE(model.setExpensePayment(0, payment));

        QString error;
        CHECK_FALSE(model.replaceExpense(0, "12.345", d(2027, 2, 9), "Dining points", &error));
        CHECK(error == kWholeCents);
        CHECK(model.expenses().at(0).amountCents == 1250);
        CHECK(model.expenses().at(0).date == d(2027, 2, 1));
        CHECK(model.expenses().at(0).paidWith == payment);
    }
}

TEST_CASE("replacing a card expense with a fraction of a cent is still fine") {
    BudgetModel model;
    REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
    QString error;
    REQUIRE(model.replaceExpense(0, "12.345", d(2027, 2, 1), "Dining points", &error));
    CHECK(model.expenses().at(0).amountCents.toString() == QStringLiteral("1234.5"));
}

// ---- The Model's dining entry rules now -------------------------------------------------

TEST_CASE("addDiningEntry refuses a Purchase or a BalanceUpdate with the expense message") {
    BudgetModel model;
    for (const DiningEntry &e : {buy(jan(5), 1250), setTo(jan(5), 90000), plusBuy(jan(5), 450),
                                 plusSetTo(jan(5), 3500), setTo(jan(5), 0)}) {
        QString error;
        CHECK_FALSE(model.addDiningEntry(e, &error));
        CHECK(error == kUseExpenses);
    }
    CHECK(model.diningEntries().isEmpty());
}

TEST_CASE("replaceDiningEntry refuses a Purchase or a BalanceUpdate and the old entry stays") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(topUp(jan(5), 2500)));
    for (const DiningEntry &e : {buy(jan(6), 1250), setTo(jan(6), 90000), plusBuy(jan(6), 450),
                                 plusSetTo(jan(6), 3500)}) {
        QString error;
        CHECK_FALSE(model.replaceDiningEntry(0, e, &error));
        CHECK(error == kUseExpenses);
    }
    REQUIRE(model.diningEntries().size() == 1);
    checkSame(model.diningEntries().at(0), topUp(jan(5), 2500));
}

TEST_CASE("addDiningEntry accepts an Adjustment of negative, zero and positive cents on either wallet") {
    BudgetModel model;
    qsizetype count = 0;
    for (const DiningWallet wallet : {DiningWallet::Resident, DiningWallet::DiningPlus}) {
        for (const qint64 cents : {qint64(-8750), qint64(0), qint64(1250)}) {
            CAPTURE(cents);
            QString error;
            REQUIRE(model.addDiningEntry(entry(wallet, DiningEntryKind::Adjustment, jan(8), cents), &error));
            ++count;
            REQUIRE(model.diningEntries().size() == count);
            const DiningEntry &stored = model.diningEntries().last();
            CHECK(stored.kind == DiningEntryKind::Adjustment);
            CHECK(stored.wallet == wallet);
            CHECK(stored.cents == cents);
            CHECK(stored.date == jan(8));
        }
    }
}

TEST_CASE("replaceDiningEntry accepts an Adjustment of any cents, and a top-up still needs Dining Plus") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(topUp(jan(5), 2500)));
    QString error;
    REQUIRE(model.replaceDiningEntry(0, adjust(jan(6), -300), &error));
    CHECK(model.diningEntries().at(0).kind == DiningEntryKind::Adjustment);
    CHECK(model.diningEntries().at(0).cents == -300);
    REQUIRE(model.replaceDiningEntry(0, plusAdjust(jan(6), 0), &error));
    CHECK(model.diningEntries().at(0).cents == 0);
    CHECK_FALSE(model.replaceDiningEntry(0, entry(DiningWallet::Resident, DiningEntryKind::DiningPlusTopUp, jan(6), 100), &error));
}

// ---- diningLedger ------------------------------------------------------------------------

TEST_CASE("diningLedger is empty for an empty model, and holds only the entries without prepaid expenses") {
    BudgetModel empty;
    CHECK(empty.diningLedger().isEmpty());

    BudgetModel model;
    REQUIRE(model.addDiningEntry(topUp(jan(5), 2500)));
    REQUIRE(model.addExpense("9.00", jan(6), "Food"));
    const QVector<DiningEntry> ledger = model.diningLedger();
    REQUIRE(ledger.size() == 1);
    checkSame(ledger.at(0), topUp(jan(5), 2500));
}

TEST_CASE("diningLedger lists the dining entries in order, then one Purchase per prepaid expense in expense order") {
    BudgetModel model;
    REQUIRE(model.addDiningEntry(topUp(jan(5), 2500)));
    REQUIRE(model.addDiningEntry(adjust(jan(9), -300)));
    REQUIRE(model.addExpense("5.00", jan(6), "Food", QStringList{}, "Lunch", ""));          // card: left out
    REQUIRE(model.addExpense("12.50", jan(7), "Dining points", QStringList{}, "Benson", ""));   // points
    REQUIRE(model.addExpense("4.50", jan(8), "Dining points", QStringList{}, "", ""));          // Dining Plus
    REQUIRE(model.addExpense("3.00", jan(3), "Dining points", QStringList{}, "Cellar", ""));    // points, earliest date
    REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(2, ExpensePayment::DiningPlus));
    REQUIRE(model.setExpensePayment(3, ExpensePayment::DiningPoints));

    const QVector<DiningEntry> ledger = model.diningLedger();
    REQUIRE(ledger.size() == 5);
    checkSame(ledger.at(0), topUp(jan(5), 2500));
    checkSame(ledger.at(1), adjust(jan(9), -300));
    checkSame(ledger.at(2), entry(DiningWallet::Resident, DiningEntryKind::Purchase, jan(7), 1250, "Benson"));
    checkSame(ledger.at(3), entry(DiningWallet::DiningPlus, DiningEntryKind::Purchase, jan(8), 450, ""));
    checkSame(ledger.at(4), entry(DiningWallet::Resident, DiningEntryKind::Purchase, jan(3), 300, "Cellar"));
}

TEST_CASE("the ledger feeds the pure functions, so an expense paid with points lowers the balance") {
    BudgetModel model;
    REQUIRE(model.addDiningQuarter(winter()));
    REQUIRE(model.addDiningEntry(topUp(jan(4), 5000)));
    REQUIRE(model.addExpense("12.50", jan(5), "Dining points"));
    REQUIRE(model.addExpense("10.00", jan(6), "Dining points"));
    REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
    REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPlus));

    const QVector<DiningEntry> ledger = model.diningLedger();
    CHECK(diningBalanceCents(model.diningQuarters().at(0), ledger, jan(5)) == 98750);
    CHECK(diningPlusBalanceCents(ledger, jan(6)) == 4000);

    // Back to card: both balances recover exactly.
    REQUIRE(model.setExpensePayment(0, ExpensePayment::Card));
    REQUIRE(model.setExpensePayment(1, ExpensePayment::Card));
    CHECK(diningBalanceCents(model.diningQuarters().at(0), model.diningLedger(), jan(6)) == 100000);
    CHECK(diningPlusBalanceCents(model.diningLedger(), jan(6)) == 5000);
}
