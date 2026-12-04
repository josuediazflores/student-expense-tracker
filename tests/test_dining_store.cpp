// Dining points in the saved file: a round trip of quarters and entries, the hidden flag in
// app_settings, no schema version bump, files from before this feature (version 2, 3 and a
// version 4 with no dining tables), and rows that must fail the load cleanly. Built from
// docs/plans/dining-points.md "Lane build spec" (Store). Real SQLite files in a temp dir.
#include "doctest.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DiningPoints.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>
#include <utility>

using namespace persistence_test;

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

DiningQuarter quarter(const QString &name, const QDate &start, const QDate &end, qint64 starting,
                      qint64 carried = 0, qint64 setAside = 0,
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

using Wallet = DiningWallet;
using Kind = DiningEntryKind;

void checkSameQuarter(const DiningQuarter &a, const DiningQuarter &b) {
    CHECK(a.name == b.name);
    CHECK(a.plan == b.plan);
    CHECK(a.start == b.start);
    CHECK(a.end == b.end);
    CHECK(a.startingCents == b.startingCents);
    CHECK(a.carriedCents == b.carriedCents);
    CHECK(a.setAsideCents == b.setAsideCents);
}

void checkSameEntry(const DiningEntry &a, const DiningEntry &b) {
    CHECK(a.wallet == b.wallet);
    CHECK(a.kind == b.kind);
    CHECK(a.date == b.date);
    CHECK(a.cents == b.cents);
    CHECK(a.place == b.place);
}

// Two quarters and every wallet and kind the model accepts now (top-ups and adjustments),
// in a deliberately non-date order. Top-ups live in dining_entries, adjustments in
// dining_adjustments, and both share one position numbering.
QVector<DiningQuarter> sampleQuarters() {
    return {quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 153600, 4000, 15000, "Junior/Senior"),
            quarter("Fall 2026", d(2026, 9, 21), d(2026, 12, 11), 261700)};
}

QVector<DiningEntry> sampleEntries() {
    return {entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 2, 3), 1250, "Benson"),
            entry(Wallet::Resident, Kind::Adjustment, d(2027, 1, 20), 4500),
            entry(Wallet::DiningPlus, Kind::Adjustment, d(2027, 1, 25), -450),
            entry(Wallet::DiningPlus, Kind::Adjustment, d(2027, 1, 30), 5000),
            entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 1, 28), 2500),
            entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 2, 1), 99, "O'Reilly's \"Deli\"")};
}

BudgetModel sampleModel() {
    BudgetModel model;
    for (const DiningQuarter &q : sampleQuarters()) REQUIRE(model.addDiningQuarter(q));
    for (const DiningEntry &e : sampleEntries()) REQUIRE(model.addDiningEntry(e));
    return model;
}

void saveFresh(const QString &path, const BudgetModel &model) {
    BudgetStore store(path);
    BudgetModel loaded;
    REQUIRE(store.load(loaded));
    REQUIRE(store.save(model));
}

bool hasTable(const QString &path, const char *table) {
    return rawInt(path, QStringLiteral("SELECT COUNT(*) FROM sqlite_master"
                                       " WHERE type = 'table' AND name = '%1'")
                            .arg(QLatin1String(table))) == 1;
}

int userVersion(const QString &path) { return rawInt(path, "PRAGMA user_version"); }

// A current-version file made by the store itself (so it already has the dining tables).
void makeCurrentFile(TempDir &tmp) {
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(store.save(model));
}

// The v2 and v3 files as earlier builds wrote them (no dining tables), with one budget and
// one expense each.
bool writeV2(const QString &path) {
    return rawExec(path, {QStringLiteral("CREATE TABLE budgets(position INTEGER PRIMARY KEY,"
                                         " category TEXT NOT NULL, amount_cents INTEGER NOT NULL,"
                                         " start_date TEXT NOT NULL, end_date TEXT NOT NULL)"),
                          QStringLiteral("CREATE TABLE expenses(position INTEGER PRIMARY KEY,"
                                         " amount_dollars TEXT NOT NULL, date TEXT NOT NULL,"
                                         " category TEXT NOT NULL DEFAULT '')"),
                          QStringLiteral("INSERT INTO budgets VALUES(0, 'Food', 10000, '2026-03-01', '2026-03-31')"),
                          QStringLiteral("INSERT INTO expenses VALUES(0, '12.5', '2026-03-02', 'Food')"),
                          QStringLiteral("PRAGMA user_version = 2")});
}

bool writeV3(const QString &path) {
    return rawExec(path, {QStringLiteral("CREATE TABLE budgets(position INTEGER PRIMARY KEY,"
                                         " category TEXT NOT NULL, amount_cents INTEGER NOT NULL,"
                                         " start_date TEXT NOT NULL, end_date TEXT NOT NULL)"),
                          QStringLiteral("CREATE TABLE expenses(position INTEGER PRIMARY KEY,"
                                         " amount_dollars TEXT NOT NULL, date TEXT NOT NULL,"
                                         " category TEXT NOT NULL DEFAULT '',"
                                         " tags TEXT NOT NULL DEFAULT '[]')"),
                          QStringLiteral("INSERT INTO budgets VALUES(0, 'Food', 10000, '2026-03-01', '2026-03-31')"),
                          QStringLiteral("INSERT INTO expenses VALUES(0, '12.5', '2026-03-02', 'Food', '[]')"),
                          QStringLiteral("PRAGMA user_version = 3")});
}

QString quarterRow(const QString &name, const QString &start, const QString &end, qint64 starting,
                   qint64 carried = 0, qint64 setAside = 0, const QString &plan = "Preferred",
                   int position = 0) {
    return QStringLiteral("INSERT INTO dining_quarters VALUES(%1, '%2', '%3', '%4', '%5', %6, %7, %8)")
        .arg(position).arg(name, plan, start, end).arg(starting).arg(carried).arg(setAside);
}

QString entryRow(const QString &wallet, const QString &kind, const QString &date, qint64 cents,
                 const QString &place = QString(), int position = 0) {
    return QStringLiteral("INSERT INTO dining_entries VALUES(%1, '%2', '%3', '%4', %5, '%6')")
        .arg(position).arg(wallet, kind, date).arg(cents).arg(place);
}
}  // namespace

// ---- Round trips ----------------------------------------------------------------------

TEST_CASE("a new file round-trips every quarter and entry exactly, in order") {
    TempDir tmp;
    saveFresh(tmp.path(), sampleModel());

    const BudgetModel loaded = reopen(tmp.path());
    const QVector<DiningQuarter> quarters = sampleQuarters();
    const QVector<DiningEntry> entries = sampleEntries();
    REQUIRE(loaded.diningQuarters().size() == quarters.size());
    for (qsizetype i = 0; i < quarters.size(); ++i) checkSameQuarter(loaded.diningQuarters().at(i), quarters.at(i));
    REQUIRE(loaded.diningEntries().size() == entries.size());
    for (qsizetype i = 0; i < entries.size(); ++i) {
        CAPTURE(i);
        checkSameEntry(loaded.diningEntries().at(i), entries.at(i));
    }
    CHECK(loaded.diningEntries().at(1).place.isEmpty());  // an empty place stays empty
}

TEST_CASE("the file holds the documented table layout and texts") {
    TempDir tmp;
    saveFresh(tmp.path(), sampleModel());

    const QVector<QVariantList> quarters = rawRows(
        tmp.path(), "SELECT name, plan, start_date, end_date, starting_cents, carried_cents,"
                    " set_aside_cents FROM dining_quarters ORDER BY position");
    REQUIRE(quarters.size() == 2);
    CHECK(quarters.at(0) == QVariantList{QString("Winter 2027"), QString("Junior/Senior"), QString("2027-01-04"),
                                         QString("2027-03-19"), 153600, 4000, 15000});
    CHECK(quarters.at(1).at(0).toString() == "Fall 2026");

    const QVector<QVariantList> entries = rawRows(
        tmp.path(), "SELECT position, wallet, kind, entry_date, cents, place FROM dining_entries ORDER BY position");
    REQUIRE(entries.size() == 3);
    CHECK(entries.at(0) == QVariantList{0, QString("dining_plus"), QString("dining_plus_top_up"), QString("2027-02-03"), 1250, QString("Benson")});
    CHECK(entries.at(1) == QVariantList{4, QString("dining_plus"), QString("dining_plus_top_up"), QString("2027-01-28"), 2500, QString("")});
    CHECK(entries.at(2).at(0).toInt() == 5);

    const QVector<QVariantList> adjustments = rawRows(
        tmp.path(), "SELECT position, wallet, adjust_date, cents FROM dining_adjustments ORDER BY position");
    REQUIRE(adjustments.size() == 3);
    CHECK(adjustments.at(0) == QVariantList{1, QString("resident"), QString("2027-01-20"), 4500});
    CHECK(adjustments.at(1) == QVariantList{2, QString("dining_plus"), QString("2027-01-25"), -450});
    CHECK(adjustments.at(2) == QVariantList{3, QString("dining_plus"), QString("2027-01-30"), 5000});
}

TEST_CASE("saving again after removing quarters and entries drops their rows") {
    TempDir tmp;
    saveFresh(tmp.path(), sampleModel());
    REQUIRE(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 3);
    REQUIRE(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 3);

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.removeDiningEntry(0));
        REQUIRE(model.removeDiningEntry(0));
        REQUIRE(store.save(model));
    }
    // Four entries are left: two adjustments and two top-ups, renumbered 0..3 across both tables.
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 2);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_adjustments") == 2);
    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.diningEntries().size() == 4);
    checkSameEntry(loaded.diningEntries().at(0), sampleEntries().at(2));
    CHECK(loaded.diningQuarters().size() == 2);
}

TEST_CASE("the hidden flag round-trips, and its app_settings row is removed when shown again") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        CHECK_FALSE(model.diningCardHidden());
        model.setDiningCardHidden(true);
        REQUIRE(store.save(model));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM app_settings WHERE key = 'dining_card_hidden'") == 1);
    const QVector<QVariantList> row = rawRows(tmp.path(), "SELECT value FROM app_settings WHERE key = 'dining_card_hidden'");
    REQUIRE(row.size() == 1);
    CHECK(row.at(0).at(0).toString() == "1");
    CHECK(reopen(tmp.path()).diningCardHidden());

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.diningCardHidden());
        model.setDiningCardHidden(false);
        REQUIRE(store.save(model));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM app_settings WHERE key = 'dining_card_hidden'") == 0);
    CHECK_FALSE(reopen(tmp.path()).diningCardHidden());
}

TEST_CASE("the schema version stays 4 for a new file, after a save, and after a reload") {
    TempDir tmp;
    saveFresh(tmp.path(), sampleModel());
    CHECK(userVersion(tmp.path()) == 4);
    (void)reopen(tmp.path());
    CHECK(userVersion(tmp.path()) == 4);
    CHECK(hasTable(tmp.path(), "dining_quarters"));
    CHECK(hasTable(tmp.path(), "dining_entries"));
    CHECK(hasTable(tmp.path(), "dining_adjustments"));
}

TEST_CASE("rows written by hand in the documented format load as written, top-ups and adjustments merged by position") {
    TempDir tmp;
    makeCurrentFile(tmp);
    REQUIRE(rawExec(tmp.path(), {quarterRow("Winter 2027", "2027-01-04", "2027-03-19", 261700, 4000, 15000, "Basic"),
                                 entryRow("dining_plus", "dining_plus_top_up", "2027-02-01", 2500, "", 0),
                                 QStringLiteral("INSERT INTO dining_adjustments VALUES(1, 'resident', '2027-02-02', -8750)"),
                                 entryRow("dining_plus", "dining_plus_top_up", "2027-02-03", 1250, "Benson", 2)}));

    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.diningQuarters().size() == 1);
    checkSameQuarter(loaded.diningQuarters().at(0), quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700, 4000, 15000, "Basic"));
    REQUIRE(loaded.diningEntries().size() == 3);
    checkSameEntry(loaded.diningEntries().at(0), entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 2, 1), 2500));
    checkSameEntry(loaded.diningEntries().at(1), entry(Wallet::Resident, Kind::Adjustment, d(2027, 2, 2), -8750));
    checkSameEntry(loaded.diningEntries().at(2), entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 2, 3), 1250, "Benson"));
}

// ---- Files from before this feature ---------------------------------------------------

TEST_CASE("a version 4 file saved before dining points loads, keeps every row, and gains the tables") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addBudget({"Meal plan", 25000, d(2026, 11, 1), d(2026, 12, 1)}));
        REQUIRE(model.addExpense("12.50", d(2026, 11, 5), "Groceries"));
        REQUIRE(model.addExpense("7", d(2026, 11, 6), "Meal plan"));
        IncomePlan plan;
        plan.monthlyMoneyCents = 120000;
        FixedBill rent;
        rent.name = "Rent";
        rent.amountCents = 65000;
        plan.bills = {rent};
        REQUIRE(model.setIncomePlan(plan));
        REQUIRE(store.save(model));
    }
    // The file as the build before this feature left it: no dining tables.
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("DROP TABLE dining_quarters"), QStringLiteral("DROP TABLE dining_entries")}));
    REQUIRE_FALSE(hasTable(tmp.path(), "dining_quarters"));
    REQUIRE_FALSE(hasTable(tmp.path(), "dining_entries"));
    REQUIRE(userVersion(tmp.path()) == 4);
    const auto expensesBefore = rawRows(tmp.path(), "SELECT * FROM expenses ORDER BY position");
    const auto budgetsBefore = rawRows(tmp.path(), "SELECT * FROM budgets ORDER BY position");

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.budgets().size() == 1);
        CHECK(model.budgets().at(0).category == "Meal plan");
        CHECK(model.budgets().at(0).amountCents == 25000);
        REQUIRE(model.expenses().size() == 2);
        CHECK(model.expenses().at(0).category == "Groceries");
        CHECK(model.expenses().at(1).amountCents.toString() == "700");
        REQUIRE(model.incomePlan().has_value());
        CHECK(model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
        CHECK(model.incomePlan()->bills.size() == 1);
        CHECK(model.diningQuarters().isEmpty());
        CHECK(model.diningEntries().isEmpty());
        CHECK_FALSE(model.diningCardHidden());

        CHECK(hasTable(tmp.path(), "dining_quarters"));
        CHECK(hasTable(tmp.path(), "dining_entries"));
        CHECK(userVersion(tmp.path()) == 4);

        // Dining data can now be saved to the same file.
        REQUIRE(model.addDiningQuarter(quarter("Winter 2027", d(2027, 1, 4), d(2027, 3, 19), 261700)));
        REQUIRE(store.save(model));
    }
    CHECK(rawRows(tmp.path(), "SELECT * FROM expenses ORDER BY position") == expensesBefore);
    CHECK(rawRows(tmp.path(), "SELECT * FROM budgets ORDER BY position") == budgetsBefore);
    CHECK(reopen(tmp.path()).diningQuarters().size() == 1);
}

TEST_CASE("a version 2 file still upgrades with its backup, keeps its rows, and gains the dining tables") {
    TempDir tmp;
    REQUIRE(writeV2(tmp.path()));
    const QString backup = tmp.path() + QStringLiteral(".v2-backup.sqlite");

    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));

    CHECK(userVersion(tmp.path()) == 4);
    REQUIRE(QFile::exists(backup));
    CHECK(userVersion(backup) == 2);
    CHECK_FALSE(hasTable(backup, "dining_quarters"));  // the backup is the file as it was
    REQUIRE(model.budgets().size() == 1);
    REQUIRE(model.expenses().size() == 1);
    CHECK(model.expenses().at(0).amountCents.toString() == "1250");
    CHECK(hasTable(tmp.path(), "dining_quarters"));
    CHECK(hasTable(tmp.path(), "dining_entries"));
    CHECK(model.diningQuarters().isEmpty());
}

TEST_CASE("a version 3 file still upgrades with its backup, keeps its rows, and gains the dining tables") {
    TempDir tmp;
    REQUIRE(writeV3(tmp.path()));
    const QString backup = tmp.path() + QStringLiteral(".v3-backup.sqlite");

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        CHECK(userVersion(tmp.path()) == 4);
        REQUIRE(QFile::exists(backup));
        CHECK(userVersion(backup) == 3);
        REQUIRE(model.expenses().size() == 1);
        CHECK(model.budgets().at(0).category == "Food");
        CHECK(hasTable(tmp.path(), "dining_quarters"));
        CHECK(hasTable(tmp.path(), "dining_entries"));

        REQUIRE(model.addDiningEntry(entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2027, 2, 1), 2500)));
        model.setDiningCardHidden(true);
        REQUIRE(store.save(model));
    }
    const BudgetModel loaded = reopen(tmp.path());
    CHECK(loaded.diningEntries().size() == 1);
    CHECK(loaded.diningCardHidden());
    CHECK(userVersion(tmp.path()) == 4);
}

// ---- Bad saved rows -------------------------------------------------------------------

namespace {
struct BadRows {
    const char *label;
    QStringList statements;
};
}  // namespace

TEST_CASE("a bad dining row fails the load, says so, and leaves the caller's model unchanged") {
    const QString goodQuarter = quarterRow("Fall 2026", "2026-09-21", "2026-12-11", 261700, 0, 0, "Preferred", 0);
    const QVector<BadRows> cases = {
        {"unknown wallet text", {entryRow("meal_swipes", "dining_plus_top_up", "2027-02-01", 1250)}},
        {"unknown kind text", {entryRow("resident", "refund", "2027-02-01", 1250)}},
        {"bad entry date", {entryRow("dining_plus", "dining_plus_top_up", "not-a-date", 1250)}},
        {"impossible entry date", {entryRow("dining_plus", "dining_plus_top_up", "2027-02-30", 1250)}},
        {"bad quarter date", {quarterRow("Winter 2027", "soon", "2027-03-19", 261700)}},
        {"quarter ends before it starts", {quarterRow("Winter 2027", "2027-03-19", "2027-01-04", 261700)}},
        {"quarter with unknown plan", {quarterRow("Winter 2027", "2027-01-04", "2027-03-19", 261700, 0, 0, "Gold")}},
        {"carried over 100 points", {quarterRow("Winter 2027", "2027-01-04", "2027-03-19", 261700, 10001)}},
        {"negative starting points", {quarterRow("Winter 2027", "2027-01-04", "2027-03-19", -5)}},
        {"set aside above the opening", {quarterRow("Winter 2027", "2027-01-04", "2027-03-19", 33600, 0, 33601, "Apartment")}},
        {"overlapping quarters",
         {goodQuarter, quarterRow("Winter 2027", "2026-12-11", "2027-03-19", 261700, 0, 0, "Preferred", 1)}},
        {"zero-cent top-up", {entryRow("dining_plus", "dining_plus_top_up", "2027-02-01", 0)}},
        {"negative top-up cents", {entryRow("dining_plus", "dining_plus_top_up", "2027-02-01", -100)}},
        {"top-up in the resident wallet", {entryRow("resident", "dining_plus_top_up", "2027-02-01", 2500)}},
        {"place of 41 characters", {entryRow("dining_plus", "dining_plus_top_up", "2027-02-01", 1250, QString(41, 'p'))}},
        {"a good row before a bad one",
         {goodQuarter, entryRow("dining_plus", "dining_plus_top_up", "2026-10-01", 1250, "Benson", 0),
          entryRow("dining_plus", "dining_plus_top_up", "bad", 1250, "", 1)}},
    };

    for (const BadRows &bad : cases) {
        CAPTURE(bad.label);
        TempDir tmp;
        makeCurrentFile(tmp);
        REQUIRE(rawExec(tmp.path(), bad.statements));

        // A model that already holds dining data and a budget: none of it may change.
        BudgetModel model;
        REQUIRE(model.addBudget({"Food", 10000, d(2026, 1, 1), d(2026, 1, 31)}));
        REQUIRE(model.addDiningQuarter(quarter("Sentinel", d(2030, 1, 4), d(2030, 3, 19), 33600, 0, 0, "Apartment")));
        REQUIRE(model.addDiningEntry(entry(Wallet::DiningPlus, Kind::DiningPlusTopUp, d(2030, 2, 1), 777, "Keep me")));
        model.setDiningCardHidden(true);

        BudgetStore store(tmp.path());
        QString error;
        CHECK_FALSE(store.load(model, &error));
        CHECK(error.startsWith("The saved dining points were rejected."));

        REQUIRE(model.diningQuarters().size() == 1);
        CHECK(model.diningQuarters().at(0).name == "Sentinel");
        REQUIRE(model.diningEntries().size() == 1);
        CHECK(model.diningEntries().at(0).place == "Keep me");
        CHECK(model.diningCardHidden());
        CHECK(model.budgets().size() == 1);
    }
}

TEST_CASE("a file with a bad dining row refuses saves, so the bad rows are not overwritten") {
    TempDir tmp;
    makeCurrentFile(tmp);
    REQUIRE(rawExec(tmp.path(), {entryRow("meal_swipes", "dining_plus_top_up", "2027-02-01", 1250)}));

    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    REQUIRE_FALSE(store.load(model, &error));
    CHECK_FALSE(store.save(model));
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries WHERE wallet = 'meal_swipes'") == 1);
}
