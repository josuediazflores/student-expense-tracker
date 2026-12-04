// An expense's name and note, and the version 4 upgrade that stores them.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QFile>

using namespace persistence_test;

namespace {
const QDate kMar2(2026, 3, 2);

int userVersion(const QString &path) { return rawInt(path, "PRAGMA user_version"); }

// A version 3 file exactly as BudgetStore wrote it before names: categories and tags.
bool writeV3(const QString &path) {
    return rawExec(path, {
        QStringLiteral("CREATE TABLE budgets("
                       "position INTEGER PRIMARY KEY,"
                       " category TEXT NOT NULL CHECK(length(category) > 0),"
                       " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0),"
                       " start_date TEXT NOT NULL,"
                       " end_date TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE expenses("
                       "position INTEGER PRIMARY KEY,"
                       " amount_dollars TEXT NOT NULL CHECK(typeof(amount_dollars) = 'text'),"
                       " date TEXT NOT NULL,"
                       " category TEXT NOT NULL DEFAULT '',"
                       " tags TEXT NOT NULL DEFAULT '[]')"),
        QStringLiteral("INSERT INTO budgets VALUES(0, 'Food', 10000, '2026-03-01', '2026-03-31')"),
        QStringLiteral("INSERT INTO expenses VALUES(0, '12.345', '2026-03-02', 'Food',"
                       " '[\"lunch\"]')"),
        QStringLiteral("INSERT INTO expenses VALUES(1, '4', '2026-03-03', '', '[]')"),
        QStringLiteral("PRAGMA user_version = 3"),
    });
}

bool hasTable(const QString &path, const char *table) {
    return rawInt(path, QStringLiteral("SELECT COUNT(*) FROM sqlite_master"
                                       " WHERE type = 'table' AND name = '%1'")
                            .arg(QLatin1String(table))) == 1;
}
}  // namespace

TEST_CASE("Expense name: trimmed, empty allowed, and at most 60 characters") {
    BudgetModel model;
    QString error;

    REQUIRE(model.addExpense("5", kMar2, "Food", {}, "  Walmart  ", QString(), &error));
    CHECK(model.expenses().at(0).name == QStringLiteral("Walmart"));

    REQUIRE(model.addExpense("5", kMar2, "Food", {}, QString(), QString(), &error));
    CHECK(model.expenses().at(1).name.isEmpty());

    REQUIRE(model.addExpense("5", kMar2, "Food", {}, QString(60, 'a'), QString(), &error));
    CHECK(model.expenses().at(2).name.size() == 60);

    CHECK_FALSE(model.addExpense("5", kMar2, "Food", {}, QString(61, 'a'), QString(), &error));
    CHECK(error == QStringLiteral("A name cannot be longer than 60 characters."));
    CHECK(model.expenses().size() == 3);
}

TEST_CASE("Expense name: spaces around a 60-character name don't count toward the limit") {
    BudgetModel model;
    CHECK(model.addExpense("5", kMar2, "Food", {}, " " + QString(60, 'a') + " ", QString()));
}

TEST_CASE("Expense note: trimmed and at most 500 characters") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addExpense("5", kMar2, "Food", {}, QString(), " split with Sam ", &error));
    CHECK(model.expenses().at(0).note == QStringLiteral("split with Sam"));
    CHECK(model.addExpense("5", kMar2, "Food", {}, QString(), QString(500, 'n'), &error));
    CHECK_FALSE(model.addExpense("5", kMar2, "Food", {}, QString(), QString(501, 'n'), &error));
    CHECK(error == QStringLiteral("A note cannot be longer than 500 characters."));
}

TEST_CASE("Expense name: a bad amount is reported before a long name") {
    BudgetModel model;
    QString error;
    CHECK_FALSE(model.addExpense("abc", kMar2, "Food", {}, QString(61, 'a'), QString(), &error));
    CHECK(error == QStringLiteral("Enter a decimal dollar amount such as 12.99."));
}

TEST_CASE("Expense name: replacing without a name keeps the name and note") {
    BudgetModel model;
    REQUIRE(model.addExpense("5", kMar2, "Food", {"lunch"}, "Chipotle", "with Sam"));

    REQUIRE(model.replaceExpense(0, "7", kMar2, "Dining out", {"dinner"}));
    CHECK(model.expenses().at(0).name == QStringLiteral("Chipotle"));
    CHECK(model.expenses().at(0).note == QStringLiteral("with Sam"));

    REQUIRE(model.replaceExpense(0, "7", kMar2, "Dining out"));
    CHECK(model.expenses().at(0).name == QStringLiteral("Chipotle"));
    CHECK(model.expenses().at(0).tags == QStringList{"dinner"});

    REQUIRE(model.replaceExpense(0, "7", kMar2, "Dining out", {}, "Panda Express", QString()));
    CHECK(model.expenses().at(0).name == QStringLiteral("Panda Express"));
    CHECK(model.expenses().at(0).note.isEmpty());
}

TEST_CASE("Expense name: a rejected replacement leaves the expense unchanged") {
    BudgetModel model;
    REQUIRE(model.addExpense("5", kMar2, "Food", {}, "Chipotle", QString()));
    CHECK_FALSE(model.replaceExpense(0, "7", kMar2, "Food", {}, QString(61, 'a'), QString()));
    CHECK(model.expenses().at(0).name == QStringLiteral("Chipotle"));
    CHECK(model.totalSpendingCents().toString() == QStringLiteral("500"));
}

TEST_CASE("Expense name: the controller shows it in rows and the edit form") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    REQUIRE(controller.addExpense("5", kMar2, "Food", {"lunch"}, " Trader Joe's "));
    REQUIRE(controller.addExpense("3", QDate(2026, 3, 3), "Food"));

    const BudgetScreen &screen = display.screens.back();
    REQUIRE(screen.expenses.size() == 2);
    // Newest first: the unnamed expense, then Trader Joe's.
    CHECK(screen.expenses.at(0).name.isEmpty());
    CHECK(screen.expenses.at(0).category == QStringLiteral("Food"));
    CHECK(screen.expenses.at(1).name == QStringLiteral("Trader Joe's"));

    const auto form = controller.expenseForm(1);
    REQUIRE(form.has_value());
    CHECK(form->name == QStringLiteral("Trader Joe's"));
}

TEST_CASE("Expense name: editing without a name keeps it, and the name overload changes it") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kMar2, "Food", {}, "Safeway", "weekly shop"));

    REQUIRE(controller.updateExpense(0, "6", kMar2, "Food", {"groceries"}));
    CHECK(model.expenses().at(0).name == QStringLiteral("Safeway"));

    REQUIRE(controller.updateExpense(0, "6", kMar2, "Food", {"groceries"}, "Costco"));
    CHECK(model.expenses().at(0).name == QStringLiteral("Costco"));
    CHECK(model.expenses().at(0).note == QStringLiteral("weekly shop"));

    CHECK_FALSE(controller.updateExpense(0, "6", kMar2, "Food", {}, QString(61, 'a')));
    CHECK(display.messages.back() ==
          std::pair<QString, bool>("A name cannot be longer than 60 characters.", true));
}

TEST_CASE("Expense name: name and note survive saving and reloading") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addExpense("12.345", kMar2, "Food", {"lunch"}, "Chipotle", "with Sam"));
        REQUIRE(model.addExpense("3", kMar2, QString(), {}, QString(), QString()));
        REQUIRE(store.save(model));
    }
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(model.expenses().size() == 2);
    CHECK(model.expenses().at(0).name == QStringLiteral("Chipotle"));
    CHECK(model.expenses().at(0).note == QStringLiteral("with Sam"));
    CHECK(model.expenses().at(1).name.isEmpty());
    // An empty name is stored as '' (the column is NOT NULL), not as NULL.
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses WHERE name = '' AND note = ''") == 1);
}

TEST_CASE("Version 4: a new file has the rules and settings tables") {
    TempDir tmp;
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    CHECK(userVersion(tmp.path()) == 4);
    CHECK(hasTable(tmp.path(), "category_rules"));
    CHECK(hasTable(tmp.path(), "app_settings"));
}

TEST_CASE("Version 4: a version 3 file upgrades, keeps every row, and leaves a backup") {
    TempDir tmp;
    REQUIRE(writeV3(tmp.path()));
    const auto expensesBefore = rawRows(tmp.path(), "SELECT * FROM expenses ORDER BY position");
    const QString backup = tmp.path() + QStringLiteral(".v3-backup.sqlite");
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));

        REQUIRE(model.expenses().size() == 2);
        CHECK(model.expenses().at(0).amountCents.toString() == QStringLiteral("1234.5"));
        CHECK(model.expenses().at(0).tags == QStringList{"lunch"});
        CHECK(model.expenses().at(0).name.isEmpty());
        CHECK(model.expenses().at(1).category.isEmpty());
        CHECK(model.budgets().size() == 1);
    }
    CHECK(userVersion(tmp.path()) == 4);
    CHECK(hasTable(tmp.path(), "category_rules"));
    CHECK(hasTable(tmp.path(), "app_settings"));
    REQUIRE(QFile::exists(backup));
    CHECK(userVersion(backup) == 3);
    CHECK(rawRows(backup, "SELECT * FROM expenses ORDER BY position") == expensesBefore);
}

TEST_CASE("Version 4: an upgrade that rejects a row leaves the file at version 3") {
    TempDir tmp;
    REQUIRE(writeV3(tmp.path()));
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("INSERT INTO expenses VALUES(2, '-1',"
                                                " '2026-03-04', '', '[]')")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;

    CHECK_FALSE(store.load(model, &error));
    CHECK(error.startsWith(QStringLiteral("Saved expense 3 was rejected.")));
    CHECK(userVersion(tmp.path()) == 3);
    CHECK_FALSE(hasTable(tmp.path(), "category_rules"));
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM pragma_table_info('expenses')"
                             " WHERE name = 'name'") == 0);
}
