// Subscriptions in the saved file: a round trip, the new table with no version bump, bad rows
// that must fail the load and leave everything unchanged, and files from before this feature
// (a version 4 file without the table, a version 3 file, and a file an older build rewrote).
// Built from docs/plans/subscriptions.md "Interfaces - Store" and Review Focus 2 and 5.
// Real SQLite files in a temp dir. A BudgetStore holds a lock on its file for its whole life,
// so every case releases a store (ends its scope) before another one loads the same file.
#include "doctest.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "Subscriptions.h"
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

Subscription sub(const QString &name, qint64 cents, const QString &category, int day,
                 const QDate &lastChargedMonth) {
    Subscription s;
    s.name = name;
    s.amountCents = cents;
    s.category = category;
    s.billingDay = day;
    s.lastChargedMonth = lastChargedMonth;
    return s;
}

// Netflix with a category and day 5; Gym uncategorized, on the 31st.
Subscription netflix() { return sub("Netflix", 1549, "Subscriptions", 5, d(2026, 11, 1)); }
Subscription gym() { return sub("Gym", 3000, "", 31, d(2026, 10, 1)); }

void checkSame(const Subscription &a, const Subscription &b) {
    CHECK(a.name == b.name);
    CHECK(a.amountCents == b.amountCents);
    CHECK(a.category == b.category);
    CHECK(a.billingDay == b.billingDay);
    CHECK(a.lastChargedMonth == b.lastChargedMonth);
}

// One budget, one expense and the given subscriptions, saved to a brand-new file, then released.
void saveFresh(const QString &path, const QVector<Subscription> &subs) {
    BudgetStore store(path);
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(model.addBudget({"Food", 10000, d(2026, 12, 1), d(2026, 12, 31)}));
    REQUIRE(model.addExpense(QStringLiteral("12.50"), d(2026, 12, 2), QStringLiteral("Food")));
    for (const Subscription &s : subs) {
        QString error;
        REQUIRE_MESSAGE(model.addSubscription(s, &error), error.toStdString());
    }
    REQUIRE(store.save(model));
}

bool hasTable(const QString &path, const char *table) {
    return rawInt(path, QStringLiteral("SELECT COUNT(*) FROM sqlite_master"
                                       " WHERE type = 'table' AND name = '%1'")
                            .arg(QLatin1String(table))) == 1;
}

int userVersion(const QString &path) { return rawInt(path, "PRAGMA user_version"); }

// How many files next to the database have "backup" in their name.
int backupCount(const TempDir &tmp) {
    return QDir(tmp.dir.path()).entryList({QStringLiteral("*backup*")}, QDir::Files).size();
}

QString insertRow(const QString &name, qint64 cents, int day, const QString &lastMonth,
                  int position = 5) {
    return QStringLiteral("INSERT INTO subscriptions VALUES(%1, '%2', %3, 'Subscriptions', %4, '%5')")
        .arg(position).arg(name).arg(cents).arg(day).arg(lastMonth);
}

// Saves one good subscription, releases the store, writes the bad row, then checks that the
// load fails and leaves a model that already holds a budget exactly as it was, and the file as is.
void checkBadRowFailsTheLoad(const QString &badRowSql) {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix()});
    REQUIRE(rawExec(tmp.path(), {badRowSql}));
    const int rowsBefore = rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions");
    REQUIRE(rowsBefore == 2);

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(model.addBudget({"Keep", 5000, d(2026, 1, 1), d(2026, 1, 31)}));
        CHECK_FALSE(store.load(model));
        CHECK(model.budgets().size() == 1);
        CHECK(model.budgets().at(0).category == "Keep");
        CHECK(model.subscriptions().isEmpty());
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == rowsBefore);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 1);
}

// The v3 file as the build before the dining lane wrote it: no dining or subscriptions tables.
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
}  // namespace

// ---- Round trip -----------------------------------------------------------------------

TEST_CASE("subscriptions round-trip exactly, in order, with an empty category and day 31") {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix(), gym()});

    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.subscriptions().size() == 2);
    checkSame(loaded.subscriptions().at(0), netflix());
    checkSame(loaded.subscriptions().at(1), gym());
    CHECK(loaded.subscriptions().at(1).category.isEmpty());
    CHECK(loaded.subscriptions().at(1).billingDay == 31);
    CHECK(loaded.expenses().size() == 1);
    CHECK(loaded.budgets().size() == 1);
}

TEST_CASE("saving a model with no subscriptions leaves none after a reload") {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix()});
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.removeSubscription(0));
        REQUIRE(store.save(model));
    }
    CHECK(reopen(tmp.path()).subscriptions().isEmpty());
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 0);
}

// ---- New files ------------------------------------------------------------------------

TEST_CASE("a new file makes no backup and has the subscriptions table, with no version bump") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        CHECK(model.subscriptions().isEmpty());
    }
    CHECK(hasTable(tmp.path(), "subscriptions"));
    CHECK(backupCount(tmp) == 0);
    CHECK(userVersion(tmp.path()) == 4);
}

// ---- Bad saved rows -------------------------------------------------------------------

TEST_CASE("a saved billing day of 0 fails the load and changes nothing") {
    checkBadRowFailsTheLoad(insertRow("Gym", 3000, 0, "2026-11-01"));
}

TEST_CASE("a saved billing day of 32 fails the load and changes nothing") {
    checkBadRowFailsTheLoad(insertRow("Gym", 3000, 32, "2026-11-01"));
}

TEST_CASE("a saved amount of 0 cents fails the load and changes nothing") {
    checkBadRowFailsTheLoad(insertRow("Gym", 0, 5, "2026-11-01"));
}

TEST_CASE("a saved negative amount fails the load and changes nothing") {
    checkBadRowFailsTheLoad(insertRow("Gym", -5, 5, "2026-11-01"));
}

TEST_CASE("a saved last charged month that is not the first of a month fails the load") {
    checkBadRowFailsTheLoad(insertRow("Gym", 3000, 5, "2026-12-05"));
}

TEST_CASE("a saved last charged month that is not a date fails the load") {
    checkBadRowFailsTheLoad(insertRow("Gym", 3000, 5, "garbage"));
}

TEST_CASE("a saved empty name fails the load and changes nothing") {
    checkBadRowFailsTheLoad(insertRow("", 3000, 5, "2026-11-01"));
}

TEST_CASE("two saved names that differ only in case fail the load and change nothing") {
    checkBadRowFailsTheLoad(insertRow("NETFLIX", 999, 9, "2026-11-01"));
}

// ---- Files from before this feature ---------------------------------------------------

TEST_CASE("old file: a version 4 file without the subscriptions table loads every row unchanged and leaves one v4 backup") {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix()});
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("DROP TABLE subscriptions")}));
    REQUIRE_FALSE(hasTable(tmp.path(), "subscriptions"));
    const QString backup = tmp.path() + QStringLiteral(".v4-backup.sqlite");

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.budgets().size() == 1);
        CHECK(model.budgets().at(0).category == "Food");
        CHECK(model.budgets().at(0).amountCents == 10000);
        REQUIRE(model.expenses().size() == 1);
        CHECK(model.expenses().at(0).amountCents == 1250);
        CHECK(model.expenses().at(0).category == "Food");
        CHECK(model.subscriptions().isEmpty());
    }
    CHECK(hasTable(tmp.path(), "subscriptions"));
    CHECK(userVersion(tmp.path()) == 4);
    REQUIRE(QFile::exists(backup));
    CHECK(userVersion(backup) == 4);
    CHECK_FALSE(hasTable(backup, "subscriptions"));  // the backup is the file as it was
    CHECK(backupCount(tmp) == 1);

    // Reopening takes no second backup.
    {
        const BudgetModel again = reopen(tmp.path());
        CHECK(again.expenses().size() == 1);
        CHECK(again.budgets().size() == 1);
    }
    CHECK(backupCount(tmp) == 1);
}

TEST_CASE("old file: a version 3 file upgrades with only its v3 backup and gains the subscriptions table") {
    TempDir tmp;
    REQUIRE(writeV3(tmp.path()));
    const QString v3Backup = tmp.path() + QStringLiteral(".v3-backup.sqlite");
    const QString v4Backup = tmp.path() + QStringLiteral(".v4-backup.sqlite");

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.expenses().size() == 1);
        CHECK(model.budgets().at(0).category == "Food");
        CHECK(model.subscriptions().isEmpty());
    }
    CHECK(userVersion(tmp.path()) == 4);
    REQUIRE(QFile::exists(v3Backup));
    CHECK(userVersion(v3Backup) == 3);
    CHECK_FALSE(QFile::exists(v4Backup));
    CHECK(backupCount(tmp) == 1);
    CHECK(hasTable(tmp.path(), "subscriptions"));
}

TEST_CASE("old file: an older build's rewrite of expenses keeps the subscriptions") {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix(), gym()});

    // An older build knows nothing of subscriptions: it empties expenses and writes its own rows
    // with the columns it knows.
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("DELETE FROM expenses"),
                     QStringLiteral("INSERT INTO expenses(position, amount_dollars, date, category, tags)"
                                    " VALUES(0, '9.5', '2026-12-03', 'Food', '[]')"),
                     QStringLiteral("INSERT INTO expenses(position, amount_dollars, date, category, tags)"
                                    " VALUES(1, '4', '2026-12-04', '', '[]')")}));

    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.expenses().size() == 2);
    REQUIRE(loaded.subscriptions().size() == 2);
    checkSame(loaded.subscriptions().at(0), netflix());
    checkSame(loaded.subscriptions().at(1), gym());
}

// ---- Reopening ------------------------------------------------------------------------

TEST_CASE("idempotent: loading and saving the same file three times keeps the same subscriptions and one table") {
    TempDir tmp;
    saveFresh(tmp.path(), {netflix(), gym()});
    for (int round = 0; round < 3; ++round) {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.subscriptions().size() == 2);
        REQUIRE(store.save(model));
    }
    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.subscriptions().size() == 2);
    checkSame(loaded.subscriptions().at(0), netflix());
    checkSame(loaded.subscriptions().at(1), gym());
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 2);
    CHECK(backupCount(tmp) == 0);
}
