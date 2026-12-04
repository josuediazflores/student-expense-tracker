// Logging dining points from the + button, the saved file. Built from docs/plans/dining-log.md
// (Storage, rules 9-12): expenses.paid_with, the dining_adjustments table sharing positions with
// dining_entries, the one-time migration of old purchase and balance_update rows with a single
// backup, and Delete Data. Real SQLite files in a temp dir. The pure math and the Model rules
// are in test_dining_log_model.cpp.
#include "doctest.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DiningPoints.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QVector>

using namespace persistence_test;

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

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

DiningQuarter winter() {
    DiningQuarter q;
    q.name = QStringLiteral("Winter 2027");
    q.plan = QStringLiteral("Preferred");
    q.start = d(2027, 1, 4);
    q.end = d(2027, 3, 19);
    q.startingCents = 100000;
    return q;
}

int backupCount(const TempDir &tmp) {
    return static_cast<int>(
        QDir(tmp.dir.path()).entryList({QStringLiteral("*backup*")}, QDir::Files).size());
}

// The file this build saves: load a new file and save the model.
void saveWith(const QString &path, const BudgetModel &model) {
    BudgetStore store(path);
    BudgetModel loaded;
    REQUIRE(store.load(loaded));
    REQUIRE(store.save(model));
}

// The layout the build before this feature wrote: no expenses.paid_with, no dining_adjustments,
// the subscriptions table present (so only this feature's backup can apply), user_version 4.
// With `withDining`, a Winter 2027 quarter, old purchase, balance_update and top-up rows, and
// the card expense a Dining Plus top-up is linked to. Old balances at the end of Jan 20:
// Resident 897.00 (90000 typed on Jan 8, minus the 3.00 bought on Jan 9) and Dining Plus 12.00.
QStringList oldSchema() {
    return {
        "CREATE TABLE budgets(position INTEGER PRIMARY KEY, category TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, start_date TEXT NOT NULL, end_date TEXT NOT NULL)",
        "CREATE TABLE expenses(position INTEGER PRIMARY KEY, amount_dollars TEXT NOT NULL,"
        " date TEXT NOT NULL, category TEXT NOT NULL DEFAULT '', tags TEXT NOT NULL DEFAULT '[]',"
        " name TEXT NOT NULL DEFAULT '', note TEXT NOT NULL DEFAULT '')",
        "CREATE TABLE category_rules(position INTEGER PRIMARY KEY, match_text TEXT NOT NULL,"
        " category TEXT NOT NULL)",
        "CREATE TABLE app_settings(key TEXT PRIMARY KEY, value TEXT NOT NULL)",
        "CREATE TABLE income_plan(id INTEGER PRIMARY KEY, monthly_income_cents INTEGER)",
        "CREATE TABLE fixed_bills(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, due_day INTEGER)",
        "CREATE TABLE dining_quarters(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " plan TEXT NOT NULL, start_date TEXT NOT NULL, end_date TEXT NOT NULL,"
        " starting_cents INTEGER NOT NULL, carried_cents INTEGER NOT NULL,"
        " set_aside_cents INTEGER NOT NULL)",
        "CREATE TABLE dining_entries(position INTEGER PRIMARY KEY, wallet TEXT NOT NULL,"
        " kind TEXT NOT NULL, entry_date TEXT NOT NULL, cents INTEGER NOT NULL,"
        " place TEXT NOT NULL DEFAULT '')",
        "CREATE TABLE subscriptions(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
        " amount_cents INTEGER NOT NULL, category TEXT NOT NULL DEFAULT '',"
        " billing_day INTEGER NOT NULL, last_charged_month TEXT NOT NULL)",
    };
}

bool writeOldFile(const QString &path, bool withDining) {
    QStringList sql = oldSchema();
    sql += QStringList{
        "INSERT INTO budgets VALUES(0, 'Meal plan', 25000, '2027-01-01', '2027-03-31')",
        "INSERT INTO expenses VALUES(0, '12.5', '2027-01-05', 'Food', '[]', 'Pizza', '')",
        "INSERT INTO expenses VALUES(1, '7', '2027-01-06', 'Meal plan', '[]', '', '')",
    };
    if (withDining) {
        sql += QStringList{
            "INSERT INTO expenses VALUES(2, '25', '2027-01-10', 'Meal plan', '[]', 'Dining Plus', '')",
            "INSERT INTO dining_quarters VALUES(0, 'Winter 2027', 'Preferred', '2027-01-04',"
            " '2027-03-19', 100000, 0, 0)",
            "INSERT INTO dining_entries VALUES(0, 'resident', 'purchase', '2027-01-05', 1250, 'Benson')",
            "INSERT INTO dining_entries VALUES(1, 'resident', 'purchase', '2027-01-06', 800, '')",
            // 979.50 before it (1000.00 - 12.50 - 8.00); 900.00 typed: -79.50
            "INSERT INTO dining_entries VALUES(2, 'resident', 'balance_update', '2027-01-08', 90000, '')",
            "INSERT INTO dining_entries VALUES(3, 'dining_plus', 'dining_plus_top_up', '2027-01-10', 2500, '')",
            "INSERT INTO dining_entries VALUES(4, 'dining_plus', 'purchase', '2027-01-11', 1000, 'Cellar')",
            // 15.00 before it (25.00 - 10.00); 12.00 typed: -3.00
            "INSERT INTO dining_entries VALUES(5, 'dining_plus', 'balance_update', '2027-01-12', 1200, '')",
            // dated before the only quarter: no quarter holds it
            "INSERT INTO dining_entries VALUES(6, 'resident', 'balance_update', '2026-12-01', 5000, '')",
            "INSERT INTO dining_entries VALUES(7, 'resident', 'purchase', '2027-01-09', 300, 'Late')",
            // Keep the Meal plan expense out of the old balance walk: a plain Meal plan expense
            // becomes a points expense and would also lower the balance a typed update is
            // measured against (see the Meal plan tests below, which have no old entries).
            "UPDATE expenses SET category = 'Groceries' WHERE position = 1",
        };
    }
    sql.append("PRAGMA user_version = 4");
    return rawExec(path, sql);
}

const DiningEntry *findEntry(const BudgetModel &model, DiningEntryKind kind, DiningWallet wallet,
                             const QDate &date) {
    for (const DiningEntry &e : model.diningEntries())
        if (e.kind == kind && e.wallet == wallet && e.date == date) return &e;
    return nullptr;
}
}  // namespace

// ---- paid_with ----------------------------------------------------------------------------

TEST_CASE("each Paid with value round-trips and is stored as card, dining_points or dining_plus") {
    TempDir tmp;
    {
        BudgetModel model;
        REQUIRE(model.addExpense("10.00", d(2027, 2, 1), "Food"));
        REQUIRE(model.addExpense("12.50", d(2027, 2, 2), "Dining points"));
        REQUIRE(model.addExpense("4.50", d(2027, 2, 3), "Dining points"));
        REQUIRE(model.setExpensePayment(1, ExpensePayment::DiningPoints));
        REQUIRE(model.setExpensePayment(2, ExpensePayment::DiningPlus));
        saveWith(tmp.path(), model);
    }

    const QVector<QVariantList> rows = rawRows(tmp.path(), "SELECT paid_with FROM expenses ORDER BY position");
    REQUIRE(rows.size() == 3);
    CHECK(rows.at(0).at(0).toString() == "card");
    CHECK(rows.at(1).at(0).toString() == "dining_points");
    CHECK(rows.at(2).at(0).toString() == "dining_plus");

    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.expenses().size() == 3);
    CHECK(loaded.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(loaded.expenses().at(1).paidWith == ExpensePayment::DiningPoints);
    CHECK(loaded.expenses().at(2).paidWith == ExpensePayment::DiningPlus);
    CHECK(loaded.totalSpendingCents() == 1000);  // only the card expense counts
    CHECK(loaded.expenses().at(1).amountCents == 1250);
}

TEST_CASE("adjustments round-trip with top-ups, keeping the order of diningEntries") {
    TempDir tmp;
    const QVector<DiningEntry> entries = {
        entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 2, 3), 2500),
        entry(DiningWallet::Resident, DiningEntryKind::Adjustment, d(2027, 1, 20), -8750),
        entry(DiningWallet::DiningPlus, DiningEntryKind::DiningPlusTopUp, d(2027, 1, 28), 500, "Cellar"),
        entry(DiningWallet::DiningPlus, DiningEntryKind::Adjustment, d(2027, 1, 30), 0),
        entry(DiningWallet::Resident, DiningEntryKind::Adjustment, d(2027, 2, 9), 1250),
    };
    {
        BudgetModel model;
        REQUIRE(model.addDiningQuarter(winter()));
        for (const DiningEntry &e : entries) REQUIRE(model.addDiningEntry(e));
        saveWith(tmp.path(), model);
    }

    // Top-ups and adjustments share one position numbering.
    const QVector<QVariantList> topUps = rawRows(tmp.path(), "SELECT position FROM dining_entries ORDER BY position");
    REQUIRE(topUps.size() == 2);
    CHECK(topUps.at(0).at(0).toInt() == 0);
    CHECK(topUps.at(1).at(0).toInt() == 2);
    const QVector<QVariantList> adjustments = rawRows(
        tmp.path(), "SELECT position, wallet, adjust_date, cents FROM dining_adjustments ORDER BY position");
    REQUIRE(adjustments.size() == 3);
    CHECK(adjustments.at(0) == QVariantList{1, QString("resident"), QString("2027-01-20"), -8750});
    CHECK(adjustments.at(1) == QVariantList{3, QString("dining_plus"), QString("2027-01-30"), 0});
    CHECK(adjustments.at(2) == QVariantList{4, QString("resident"), QString("2027-02-09"), 1250});

    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.diningEntries().size() == entries.size());
    for (qsizetype i = 0; i < entries.size(); ++i) {
        CAPTURE(i);
        const DiningEntry &a = loaded.diningEntries().at(i);
        CHECK(a.kind == entries.at(i).kind);
        CHECK(a.wallet == entries.at(i).wallet);
        CHECK(a.date == entries.at(i).date);
        CHECK(a.cents == entries.at(i).cents);
        CHECK(a.place == entries.at(i).place);
    }
}

TEST_CASE("an unknown paid_with text fails the load with an error and leaves the model untouched") {
    TempDir tmp;
    {
        BudgetModel model;
        REQUIRE(model.addExpense("10.00", d(2027, 2, 1), "Food"));
        REQUIRE(model.addExpense("12.50", d(2027, 2, 2), "Dining points"));
        saveWith(tmp.path(), model);
    }
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("UPDATE expenses SET paid_with = 'crypto' WHERE position = 1")}));

    BudgetModel model;
    REQUIRE(model.addExpense("99.00", d(2030, 1, 1), "Sentinel"));
    BudgetStore store(tmp.path());
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK_FALSE(error.isEmpty());

    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().at(0).category == "Sentinel");
    CHECK(model.totalSpendingCents() == 9900);
    // A file that did not load must not be saved over.
    CHECK_FALSE(store.save(model));
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'crypto'") == 1);
}

// ---- Backups -------------------------------------------------------------------------------

TEST_CASE("a new file takes no backup, and neither does a file this build saved") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        CHECK(backupCount(tmp) == 0);
        REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
        REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
        REQUIRE(model.addDiningQuarter(winter()));
        REQUIRE(model.addDiningEntry(entry(DiningWallet::Resident, DiningEntryKind::Adjustment, d(2027, 2, 2), -300)));
        REQUIRE(store.save(model));
    }
    CHECK(backupCount(tmp) == 0);
    for (int i = 0; i < 2; ++i) {
        const BudgetModel loaded = reopen(tmp.path());
        CHECK(loaded.expenses().size() == 1);
        CHECK(backupCount(tmp) == 0);
    }
}

TEST_CASE("a file from before this feature gains paid_with and the adjustments table with one backup, once") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), false));
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.expenses().size() == 2);
        CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
        // The 7.00 Meal plan expense is now a Dining points expense paid with points.
        CHECK(model.expenses().at(1).category == "Dining points");
        CHECK(model.expenses().at(1).paidWith == ExpensePayment::DiningPoints);
        CHECK(model.totalSpendingCents() == 1250);
        CHECK(model.diningEntries().isEmpty());
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM pragma_table_info('expenses') WHERE name = 'paid_with'") == 1);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM sqlite_master WHERE type = 'table' AND name = 'dining_adjustments'") == 1);
    CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);
    REQUIRE(backupCount(tmp) == 1);

    const QString backup = tmp.path() + QStringLiteral(".v4-backup.sqlite");
    REQUIRE(QFile::exists(backup));
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM pragma_table_info('expenses') WHERE name = 'paid_with'") == 0);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM expenses") == 2);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM expenses WHERE category = 'Meal plan'") == 1);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE category = 'Meal plan'") == 0);

    (void)reopen(tmp.path());
    CHECK(backupCount(tmp) == 1);
}

// ---- Migrating old purchase and balance_update rows ------------------------------------------

TEST_CASE("old purchases become expenses appended after the saved ones, paid with points by wallet") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), true));
    BudgetModel model;
    {
        BudgetStore store(tmp.path());
        REQUIRE(store.load(model));
    }

    // 3 saved expenses, then 4 converted purchases in dining order (positions 0, 1, 4, 7).
    REQUIRE(model.expenses().size() == 7);
    CHECK(model.expenses().at(0).name == "Pizza");
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(1).paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(2).name == "Dining Plus");  // the top-up's card expense stays a card expense
    CHECK(model.expenses().at(2).paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(2).category == "Dining points");  // renamed, still counted as card money

    struct Want {
        const char *amount;
        QDate date;
        const char *name;
        ExpensePayment paidWith;
    };
    const Want wants[] = {{"1250", d(2027, 1, 5), "Benson", ExpensePayment::DiningPoints},
                          {"800", d(2027, 1, 6), "", ExpensePayment::DiningPoints},
                          {"1000", d(2027, 1, 11), "Cellar", ExpensePayment::DiningPlus},
                          {"300", d(2027, 1, 9), "Late", ExpensePayment::DiningPoints}};
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        const Expense &e = model.expenses().at(3 + i);
        CHECK(e.amountCents.toString() == QString::fromLatin1(wants[i].amount));
        CHECK(e.date == wants[i].date);
        CHECK(e.category == "Dining points");
        CHECK(e.name == QString::fromLatin1(wants[i].name));
        CHECK(e.tags.isEmpty());
        CHECK(e.note.isEmpty());
        CHECK(e.paidWith == wants[i].paidWith);
    }
    // Spending reads the same: 12.50 + 7.00 + 25.00 from the saved expenses, nothing from points.
    CHECK(model.totalSpendingCents() == 4450);
}

TEST_CASE("old balance updates become adjustments, and every balance reads the same as before") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), true));
    BudgetModel model;
    {
        BudgetStore store(tmp.path());
        REQUIRE(store.load(model));
    }

    // No purchase or balance_update is left in the entries; the top-up and 3 adjustments are.
    REQUIRE(model.diningEntries().size() == 4);
    int topUps = 0, adjustments = 0;
    for (const DiningEntry &e : model.diningEntries()) {
        CHECK(e.kind != DiningEntryKind::Purchase);
        CHECK(e.kind != DiningEntryKind::BalanceUpdate);
        if (e.kind == DiningEntryKind::DiningPlusTopUp) ++topUps;
        if (e.kind == DiningEntryKind::Adjustment) ++adjustments;
    }
    CHECK(topUps == 1);
    CHECK(adjustments == 3);

    const DiningEntry *resident = findEntry(model, DiningEntryKind::Adjustment, DiningWallet::Resident, d(2027, 1, 8));
    REQUIRE(resident != nullptr);
    CHECK(resident->cents == -7950);  // 900.00 typed after 979.50
    const DiningEntry *plus = findEntry(model, DiningEntryKind::Adjustment, DiningWallet::DiningPlus, d(2027, 1, 12));
    REQUIRE(plus != nullptr);
    CHECK(plus->cents == -300);  // 12.00 typed after 15.00
    const DiningEntry *outside = findEntry(model, DiningEntryKind::Adjustment, DiningWallet::Resident, d(2026, 12, 1));
    REQUIRE(outside != nullptr);
    CHECK(outside->cents == 0);  // no quarter holds Dec 1

    // The same balances the old entries gave: Resident 897.00, Dining Plus 12.00, and the day before
    // the update the plain purchases.
    const QVector<DiningEntry> ledger = model.diningLedger();
    const DiningQuarter &q = model.diningQuarters().at(0);
    CHECK(diningBalanceCents(q, ledger, d(2027, 1, 7)) == 100000 - 1250 - 800);
    CHECK(diningBalanceCents(q, ledger, d(2027, 1, 8)) == 90000);
    CHECK(diningBalanceCents(q, ledger, d(2027, 1, 20)) == 89700);
    CHECK(diningPlusBalanceCents(ledger, d(2027, 1, 11)) == 1500);
    CHECK(diningPlusBalanceCents(ledger, d(2027, 1, 20)) == 1200);
    CHECK(diningPace(q, ledger, d(2027, 1, 20)).balanceCents == 89700);
}

TEST_CASE("the migration is written back with one backup that still holds the old rows") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), true));
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
    }

    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries WHERE kind IN ('purchase', 'balance_update')") == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 7);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 3);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'dining_points'") == 3);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'dining_plus'") == 1);
    CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);

    REQUIRE(backupCount(tmp) == 1);
    const QString backup = tmp.path() + QStringLiteral(".v4-backup.sqlite");
    REQUIRE(QFile::exists(backup));
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM dining_entries WHERE kind = 'purchase'") == 4);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM dining_entries WHERE kind = 'balance_update'") == 3);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM expenses") == 3);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM pragma_table_info('expenses') WHERE name = 'paid_with'") == 0);
}

TEST_CASE("a second load converts nothing and takes no second backup") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), true));
    BudgetModel first;
    {
        BudgetStore store(tmp.path());
        REQUIRE(store.load(first));
    }
    REQUIRE(backupCount(tmp) == 1);

    const BudgetModel second = reopen(tmp.path());
    CHECK(second.expenses().size() == first.expenses().size());
    CHECK(second.diningEntries().size() == first.diningEntries().size());
    CHECK(second.totalSpendingCents() == first.totalSpendingCents());
    CHECK(backupCount(tmp) == 1);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 7);

    // Saving what was loaded and loading again changes nothing either.
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(store.save(model));
    }
    CHECK(reopen(tmp.path()).expenses().size() == 7);
    CHECK(backupCount(tmp) == 1);
}

// ---- Migrating Meal plan (rule 12) ------------------------------------------------------------

namespace {
// A pre-feature file whose only dining data is Meal plan text: Fall 2026 opens with 2,617.00
// points, there is a Dining Plus top-up of 25.00 on Oct 12, and
//   expense 0: 100.00 "scu dining" in Meal plan on Oct 5 (Huy's case)
//   expense 1: 25.00 "Dining Plus" in Meal plan on Oct 12 (the top-up's card expense)
//   expense 2: 12.345 "Late snack" in Meal plan on Oct 13 (a fraction of a cent)
//   expense 3: 9.99 in Groceries
// plus a Meal plan budget, a student rule to Meal plan and a Meal plan subscription.
bool writeMealPlanFile(const QString &path) {
    QStringList sql = oldSchema();
    sql += QStringList{
        "INSERT INTO budgets VALUES(0, 'Meal plan', 25000, '2026-09-21', '2026-12-11')",
        "INSERT INTO expenses VALUES(0, '100', '2026-10-05', 'Meal plan', '[]', 'scu dining', '')",
        "INSERT INTO expenses VALUES(1, '25', '2026-10-12', 'Meal plan', '[]', 'Dining Plus', '')",
        "INSERT INTO expenses VALUES(2, '12.345', '2026-10-13', 'Meal plan', '[]', 'Late snack', '')",
        "INSERT INTO expenses VALUES(3, '9.99', '2026-10-14', 'Groceries', '[]', 'Safeway', '')",
        "INSERT INTO category_rules VALUES(0, 'scu cafe', 'Meal plan')",
        "INSERT INTO category_rules VALUES(1, 'walmart', 'Groceries')",
        "INSERT INTO subscriptions VALUES(0, 'Campus plan', 1500, 'Meal plan', 5, '2026-10-01')",
        "INSERT INTO dining_quarters VALUES(0, 'Fall 2026', 'Preferred', '2026-09-21',"
        " '2026-12-11', 261700, 0, 0)",
        "INSERT INTO dining_entries VALUES(0, 'dining_plus', 'dining_plus_top_up', '2026-10-12', 2500, '')",
        "PRAGMA user_version = 4",
    };
    return rawExec(path, sql);
}

const QString kExpenseSnapshot =
    QStringLiteral("SELECT position, amount_dollars, date, category, name, paid_with FROM expenses"
                   " ORDER BY position");
}  // namespace

TEST_CASE("scu dining migration: a 100 dollar Meal plan expense in a 2617.00 quarter becomes Dining points with 2517.00 left") {
    TempDir tmp;
    REQUIRE(rawExec(tmp.path(), [] {
        QStringList sql = oldSchema();
        sql += QStringList{
            "INSERT INTO expenses VALUES(0, '100', '2026-10-05', 'Meal plan', '[]', 'scu dining', '')",
            "INSERT INTO dining_quarters VALUES(0, 'Fall 2026', 'Preferred', '2026-09-21',"
            " '2026-12-11', 261700, 0, 0)",
            "PRAGMA user_version = 4",
        };
        return sql;
    }()));
    // The quarter alone shows 2,617.00 points; the old expense lowers it only once it is a points expense.
    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.expenses().size() == 1);
    const Expense &e = model.expenses().at(0);
    CHECK(e.category == "Dining points");
    CHECK(e.paidWith == ExpensePayment::DiningPoints);
    CHECK(e.name == "scu dining");
    REQUIRE(model.diningQuarters().size() == 1);
    CHECK(diningBalanceCents(model.diningQuarters().at(0), model.diningLedger(), d(2026, 11, 1)) == 251700);
    CHECK(model.totalSpendingCents() == 0);
}

TEST_CASE("a pre-feature Meal plan expense linked to a Dining Plus top-up stays Card and is renamed") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));

    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.expenses().size() == 4);
    CHECK(model.expenses().at(1).name == "Dining Plus");
    CHECK(model.expenses().at(1).category == "Dining points");
    CHECK(model.expenses().at(1).paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    // The card expenses still count as spending; the points one does not.
    CHECK(countsAsSpending(model.expenses().at(1)));
    CHECK_FALSE(countsAsSpending(model.expenses().at(0)));
    CHECK(model.diningLedger().size() == model.diningEntries().size() + 1);  // one Purchase for the points expense
}

TEST_CASE("a pre-feature Meal plan expense with a fraction of a cent stays Card and is renamed") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));

    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.expenses().size() == 4);
    const Expense &fraction = model.expenses().at(2);
    CHECK(fraction.amountCents.toString() == "1234.5");
    CHECK(fraction.category == "Dining points");
    CHECK(fraction.paidWith == ExpensePayment::Card);
    CHECK(model.expenses().at(3).category == "Groceries");
    CHECK(model.expenses().at(3).paidWith == ExpensePayment::Card);
}

TEST_CASE("a pre-feature Meal plan budget and student rule are renamed to Dining points") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));

    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.budgets().size() == 1);
    CHECK(model.budgets().at(0).category == "Dining points");
    CHECK(model.budgets().at(0).amountCents == 25000);
    REQUIRE(model.rules().size() == 2);
    CHECK(model.rules().at(0).matchText == "scu cafe");
    CHECK(model.rules().at(0).category == "Dining points");
    CHECK(model.rules().at(1).category == "Groceries");
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM budgets WHERE category = 'Meal plan'") == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM category_rules WHERE category = 'Meal plan'") == 0);
}

TEST_CASE("a pre-feature Meal plan subscription is renamed to Dining points") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));

    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.subscriptions().size() == 1);
    CHECK(model.subscriptions().at(0).name == "Campus plan");
    CHECK(model.subscriptions().at(0).category == "Dining points");
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions WHERE category = 'Meal plan'") == 0);
}

TEST_CASE("the Meal plan migration is written back after exactly one backup that keeps the old text") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));

    (void)reopen(tmp.path());

    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE category = 'Meal plan'") == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE category = 'Dining points'") == 3);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'dining_points'") == 1);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE paid_with = 'card'") == 3);
    CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);
    REQUIRE(backupCount(tmp) == 1);
    const QString backup = tmp.path() + QStringLiteral(".v4-backup.sqlite");
    REQUIRE(QFile::exists(backup));
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM expenses WHERE category = 'Meal plan'") == 3);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM budgets WHERE category = 'Meal plan'") == 1);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM category_rules WHERE category = 'Meal plan'") == 1);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM subscriptions WHERE category = 'Meal plan'") == 1);
    CHECK(rawInt(backup, "SELECT COUNT(*) FROM pragma_table_info('expenses') WHERE name = 'paid_with'") == 0);
}

TEST_CASE("a second load of a migrated Meal plan file changes nothing and takes no second backup") {
    TempDir tmp;
    REQUIRE(writeMealPlanFile(tmp.path()));
    const BudgetModel first = reopen(tmp.path());
    REQUIRE(backupCount(tmp) == 1);
    const auto expensesAfterFirst = rawRows(tmp.path(), kExpenseSnapshot);
    const auto budgetsAfterFirst = rawRows(tmp.path(), "SELECT * FROM budgets ORDER BY position");
    const auto rulesAfterFirst = rawRows(tmp.path(), "SELECT * FROM category_rules ORDER BY position");
    const auto subsAfterFirst = rawRows(tmp.path(), "SELECT * FROM subscriptions ORDER BY position");

    const BudgetModel second = reopen(tmp.path());

    CHECK(backupCount(tmp) == 1);
    CHECK(rawRows(tmp.path(), kExpenseSnapshot) == expensesAfterFirst);
    CHECK(rawRows(tmp.path(), "SELECT * FROM budgets ORDER BY position") == budgetsAfterFirst);
    CHECK(rawRows(tmp.path(), "SELECT * FROM category_rules ORDER BY position") == rulesAfterFirst);
    CHECK(rawRows(tmp.path(), "SELECT * FROM subscriptions ORDER BY position") == subsAfterFirst);
    REQUIRE(second.expenses().size() == first.expenses().size());
    for (qsizetype i = 0; i < first.expenses().size(); ++i) {
        CAPTURE(i);
        CHECK(second.expenses().at(i).category == first.expenses().at(i).category);
        CHECK(second.expenses().at(i).paidWith == first.expenses().at(i).paidWith);
    }
    CHECK(second.diningEntries().size() == first.diningEntries().size());
}

TEST_CASE("a file saved by this build keeps a custom Meal plan text untouched") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addBudget({"Meal plan", 25000, d(2027, 1, 1), d(2027, 1, 31)}));
        REQUIRE(model.addExpense("7.00", d(2027, 1, 6), "Meal plan"));
        REQUIRE(store.save(model));
    }

    const BudgetModel loaded = reopen(tmp.path());

    REQUIRE(loaded.expenses().size() == 1);
    CHECK(loaded.expenses().at(0).category == "Meal plan");
    CHECK(loaded.expenses().at(0).paidWith == ExpensePayment::Card);
    REQUIRE(loaded.budgets().size() == 1);
    CHECK(loaded.budgets().at(0).category == "Meal plan");
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE category = 'Meal plan'") == 1);
    CHECK(backupCount(tmp) == 0);
}

TEST_CASE("a pre-feature file that gained paid_with keeps Meal plan text and takes no backup") {
    TempDir tmp;
    REQUIRE(writeOldFile(tmp.path(), false));
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("ALTER TABLE expenses ADD COLUMN paid_with TEXT NOT NULL DEFAULT 'card'"),
                                 QStringLiteral("CREATE TABLE IF NOT EXISTS dining_adjustments(position INTEGER PRIMARY KEY,"
                                                " wallet TEXT NOT NULL, adjust_date TEXT NOT NULL, cents INTEGER NOT NULL)")}));

    const BudgetModel loaded = reopen(tmp.path());

    REQUIRE(loaded.expenses().size() == 2);
    CHECK(loaded.expenses().at(1).category == "Meal plan");
    CHECK(loaded.expenses().at(1).paidWith == ExpensePayment::Card);
    CHECK(loaded.budgets().at(0).category == "Meal plan");
    CHECK(backupCount(tmp) == 0);
}

// ---- Delete Data ------------------------------------------------------------------------------

TEST_CASE("saving an empty model clears adjustments and prepaid expenses from the file") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addDiningQuarter(winter()));
        REQUIRE(model.addExpense("12.50", d(2027, 2, 1), "Dining points"));
        REQUIRE(model.setExpensePayment(0, ExpensePayment::DiningPoints));
        REQUIRE(model.addDiningEntry(entry(DiningWallet::Resident, DiningEntryKind::Adjustment, d(2027, 2, 2), -300)));
        REQUIRE(model.addDiningEntry(entry(DiningWallet::DiningPlus, DiningEntryKind::Adjustment, d(2027, 2, 3), 200)));
        REQUIRE(store.save(model));
        REQUIRE(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 2);

        REQUIRE(store.save(BudgetModel()));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 0);

    const BudgetModel loaded = reopen(tmp.path());
    CHECK(loaded.expenses().isEmpty());
    CHECK(loaded.diningEntries().isEmpty());
    CHECK(loaded.diningQuarters().isEmpty());
}

TEST_CASE("a pre-feature file with lower case meal plan and upper case MEAL PLAN loads renamed to Dining points") {
    TempDir tmp;
    REQUIRE(rawExec(tmp.path(), [] {
        QStringList sql = oldSchema();
        sql += QStringList{
            "INSERT INTO budgets VALUES(0, 'MEAL PLAN', 25000, '2026-09-21', '2026-12-11')",
            "INSERT INTO expenses VALUES(0, '40', '2026-10-05', 'meal plan', '[]', 'Benson', '')",
            "INSERT INTO dining_quarters VALUES(0, 'Fall 2026', 'Preferred', '2026-09-21',"
            " '2026-12-11', 261700, 0, 0)",
            "PRAGMA user_version = 4",
        };
        return sql;
    }()));

    const BudgetModel model = reopen(tmp.path());

    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().at(0).category == "Dining points");
    CHECK(model.expenses().at(0).paidWith == ExpensePayment::DiningPoints);
    REQUIRE(model.budgets().size() == 1);
    CHECK(model.budgets().at(0).category == "Dining points");
    CHECK(model.budgets().at(0).amountCents == 25000);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE lower(category) = 'meal plan'") == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM budgets WHERE lower(category) = 'meal plan'") == 0);
}
