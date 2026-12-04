// Saved data for the one monthly amount. The amount stays in income_plan.monthly_income_cents;
// the old app_settings key monthly_budget_cents is folded in on load (the income wins when the
// plan has one, else the old monthly budget becomes the monthly money) and deleted on save.
// Every file here is a real SQLite file in a temp dir, written with raw SQL so the fixtures do
// not depend on the code under test.
#include "doctest.h"

#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QString>
#include <QStringList>

#include <optional>

using namespace persistence_test;

namespace {
const QString kKeyCount =
    QStringLiteral("SELECT COUNT(*) FROM app_settings WHERE key = 'monthly_budget_cents'");

// A current-version file with no plan, made by the store itself.
void makeCurrentFile(TempDir &tmp) {
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(store.save(model));
}

void putOldKey(TempDir &tmp, const QString &value) {
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                    "('monthly_budget_cents', '%1')")
                         .arg(value)}));
}

void putPlan(TempDir &tmp, const QString &incomeSql, const QStringList &bills = {}) {
    QStringList statements = {
        QStringLiteral("INSERT INTO income_plan(id, monthly_income_cents) VALUES(1, %1)")
            .arg(incomeSql)};
    for (int i = 0; i < bills.size(); ++i) statements.append(bills.at(i).arg(i));
    REQUIRE(rawExec(tmp.path(), statements));
}

const QString kRent500 = QStringLiteral(
    "INSERT INTO fixed_bills(position, name, amount_cents) VALUES(%1, 'Rent', 50000)");
const QString kPhone40 = QStringLiteral(
    "INSERT INTO fixed_bills(position, name, amount_cents) VALUES(%1, 'Phone', 4000)");

std::optional<qint64> moneyOf(const BudgetModel &model) {
    return model.incomePlan() ? model.incomePlan()->monthlyMoneyCents : std::nullopt;
}

// A file an older build left behind (version 1, 2 or 3) that already holds a plan row.
void makeOldVersionFile(TempDir &tmp, int version) {
    const QStringList plan = {
        QStringLiteral("CREATE TABLE income_plan(id INTEGER PRIMARY KEY CHECK(id = 1),"
                       " monthly_income_cents INTEGER)"),
        QStringLiteral("CREATE TABLE fixed_bills(position INTEGER PRIMARY KEY, name TEXT NOT NULL,"
                       " amount_cents INTEGER NOT NULL)"),
        QStringLiteral("INSERT INTO income_plan VALUES(1, 120000)"),
        QStringLiteral("INSERT INTO fixed_bills VALUES(0, 'Rent', 65000)"),
        QStringLiteral("INSERT INTO fixed_bills VALUES(1, 'Phone', 4550)"),
    };
    REQUIRE(writeRawDatabase(tmp.path(), 1, plan));
    if (version >= 2)
        REQUIRE(rawExec(tmp.path(),
                        {QStringLiteral("ALTER TABLE expenses ADD COLUMN category TEXT NOT NULL "
                                        "DEFAULT ''"),
                         QStringLiteral("PRAGMA user_version = 2")}));
    if (version >= 3)
        REQUIRE(rawExec(tmp.path(),
                        {QStringLiteral("ALTER TABLE expenses ADD COLUMN tags TEXT NOT NULL "
                                        "DEFAULT '[]'"),
                         QStringLiteral("PRAGMA user_version = 3")}));
}
}  // namespace

TEST_SUITE("monthly money saved data") {

TEST_CASE("a version 4 file with an income and an old monthly budget loads with the income") {
    TempDir tmp;
    makeCurrentFile(tmp);
    putPlan(tmp, "150000", {kRent500});
    putOldKey(tmp, "70000");

    const BudgetModel model = reopen(tmp.path());
    REQUIRE(model.incomePlan().has_value());
    CHECK(moneyOf(model) == std::optional<qint64>(150000));  // the old 700.00 is dropped
    REQUIRE(model.incomePlan()->bills.size() == 1);
    CHECK(model.incomePlan()->bills.at(0).name == "Rent");
    CHECK(model.incomePlan()->billsCents() == 50000);
}

TEST_CASE("a version 4 allowance (no income, an old monthly budget) loads the budget as the money") {
    TempDir tmp;
    makeCurrentFile(tmp);
    putPlan(tmp, "NULL", {kPhone40});
    putOldKey(tmp, "40000");

    const BudgetModel model = reopen(tmp.path());
    REQUIRE(model.incomePlan().has_value());
    // The allowance is what the student can spend: it becomes the money unchanged, with no
    // bills taken off or added to it.
    CHECK(moneyOf(model) == std::optional<qint64>(40000));
    REQUIRE(model.incomePlan()->bills.size() == 1);
    CHECK(model.incomePlan()->bills.at(0).name == "Phone");
    CHECK(model.incomePlan()->billsCents() == 4000);
}

TEST_CASE("a version 4 old monthly budget with no plan row creates a plan with that money") {
    TempDir tmp;
    makeCurrentFile(tmp);
    putOldKey(tmp, "70050");

    const BudgetModel model = reopen(tmp.path());
    REQUIRE(model.incomePlan().has_value());  // the setup counts as answered
    CHECK(moneyOf(model) == std::optional<qint64>(70050));
    CHECK(model.incomePlan()->bills.isEmpty());
}

TEST_CASE("a version 4 plan with no income and no old monthly budget has no money") {
    TempDir tmp;
    makeCurrentFile(tmp);
    putPlan(tmp, "NULL", {kPhone40});

    const BudgetModel model = reopen(tmp.path());
    REQUIRE(model.incomePlan().has_value());
    CHECK_FALSE(moneyOf(model).has_value());
    CHECK(model.incomePlan()->billsCents() == 4000);

    TempDir empty;
    makeCurrentFile(empty);
    CHECK_FALSE(reopen(empty.path()).incomePlan().has_value());  // never answered stays unanswered
}

TEST_CASE("an income of $0 is still an income, so it wins over an old monthly budget") {
    // The plan "has an amount" when the column is not NULL, even at zero.
    TempDir tmp;
    makeCurrentFile(tmp);
    putPlan(tmp, "0");
    putOldKey(tmp, "70000");
    CHECK(moneyOf(reopen(tmp.path())) == std::optional<qint64>(0));
}

TEST_CASE("version 1, 2 and 3 files with a plan row load with the amount and the bills kept") {
    for (const int version : {1, 2, 3}) {
        CAPTURE(version);
        TempDir tmp;
        makeOldVersionFile(tmp, version);
        REQUIRE(rawInt(tmp.path(), "PRAGMA user_version") == version);

        const BudgetModel model = reopen(tmp.path());
        REQUIRE(model.incomePlan().has_value());
        CHECK(moneyOf(model) == std::optional<qint64>(120000));
        REQUIRE(model.incomePlan()->bills.size() == 2);
        CHECK(model.incomePlan()->bills.at(0).name == "Rent");
        CHECK(model.incomePlan()->bills.at(0).amountCents == 65000);
        CHECK(model.incomePlan()->bills.at(1).name == "Phone");
        CHECK(model.incomePlan()->bills.at(1).amountCents == 4550);
        CHECK(model.budgets().size() == 1);  // the rest of the file loads as before
        CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);
    }
}

TEST_CASE("load, save, reload keeps the amount and removes the old monthly budget key") {
    SUBCASE("an income and an old key") {
        TempDir tmp;
        makeCurrentFile(tmp);
        putPlan(tmp, "150000", {kRent500});
        putOldKey(tmp, "70000");
        {
            BudgetStore store(tmp.path());
            BudgetModel model;
            REQUIRE(store.load(model));
            REQUIRE(store.save(model));
        }
        CHECK(rawInt(tmp.path(), kKeyCount) == 0);
        CHECK(rawInt(tmp.path(), "SELECT monthly_income_cents FROM income_plan") == 150000);
        const BudgetModel again = reopen(tmp.path());
        CHECK(moneyOf(again) == std::optional<qint64>(150000));
        CHECK(again.incomePlan()->bills.size() == 1);
    }
    SUBCASE("an allowance and an old key: the folded amount is now in the plan row") {
        TempDir tmp;
        makeCurrentFile(tmp);
        putPlan(tmp, "NULL", {kPhone40});
        putOldKey(tmp, "40000");
        {
            BudgetStore store(tmp.path());
            BudgetModel model;
            REQUIRE(store.load(model));
            REQUIRE(store.save(model));
        }
        CHECK(rawInt(tmp.path(), kKeyCount) == 0);
        CHECK(rawInt(tmp.path(), "SELECT monthly_income_cents FROM income_plan") == 40000);
        const BudgetModel again = reopen(tmp.path());
        CHECK(moneyOf(again) == std::optional<qint64>(40000));
        CHECK(again.incomePlan()->billsCents() == 4000);
    }
    SUBCASE("an old key and no plan row") {
        TempDir tmp;
        makeCurrentFile(tmp);
        putOldKey(tmp, "70050");
        {
            BudgetStore store(tmp.path());
            BudgetModel model;
            REQUIRE(store.load(model));
            REQUIRE(store.save(model));
        }
        CHECK(rawInt(tmp.path(), kKeyCount) == 0);
        CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM income_plan") == 1);
        CHECK(moneyOf(reopen(tmp.path())) == std::optional<qint64>(70050));
    }
}

TEST_CASE("loading twice without a save gives the same amount, and the file is not touched") {
    for (const bool withIncome : {true, false}) {
        CAPTURE(withIncome);
        TempDir tmp;
        makeCurrentFile(tmp);
        putPlan(tmp, withIncome ? "150000" : "NULL", {kRent500});
        putOldKey(tmp, "70000");
        const std::optional<qint64> expected = withIncome ? std::optional<qint64>(150000)
                                                          : std::optional<qint64>(70000);

        const BudgetModel first = reopen(tmp.path());
        const BudgetModel second = reopen(tmp.path());
        CHECK(moneyOf(first) == expected);
        CHECK(moneyOf(second) == expected);
        CHECK(second.incomePlan()->bills.size() == 1);
        // A load alone writes nothing: the old key is still there until the next save.
        CHECK(rawInt(tmp.path(), kKeyCount) == 1);
    }

    // The same store loading twice into one model also folds only once.
    TempDir tmp;
    makeCurrentFile(tmp);
    putPlan(tmp, "NULL");
    putOldKey(tmp, "70000");
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(store.load(model));
    CHECK(moneyOf(model) == std::optional<qint64>(70000));
}

TEST_CASE("an old monthly budget that is not a positive whole number fails the load unchanged") {
    for (const QString &bad : {QString("abc"), QString("0"), QString("-5")}) {
        for (const bool withIncome : {true, false}) {
            CAPTURE(bad);
            CAPTURE(withIncome);
            TempDir tmp;
            makeCurrentFile(tmp);
            if (withIncome) putPlan(tmp, "150000", {kRent500});
            putOldKey(tmp, bad);

            BudgetStore store(tmp.path());
            BudgetModel model;
            // The model already holds something; a rejected load must leave all of it alone.
            REQUIRE(model.addBudget({"Rent", 5000, QDate(2026, 11, 1), QDate(2026, 11, 30)}));
            IncomePlan plan;
            plan.monthlyMoneyCents = 42000;
            plan.bills = {{"Gym", 3000}};
            REQUIRE(model.setIncomePlan(plan));

            QString error;
            CHECK_FALSE(store.load(model, &error));
            CHECK(error ==
                  "The saved monthly budget was rejected. It is not a positive whole number of cents.");
            CHECK(moneyOf(model) == std::optional<qint64>(42000));
            REQUIRE(model.incomePlan()->bills.size() == 1);
            CHECK(model.incomePlan()->bills.at(0).name == "Gym");
            REQUIRE(model.budgets().size() == 1);
            CHECK(model.budgets().at(0).category == "Rent");

            // And a rejected file is never overwritten by a save.
            CHECK_FALSE(store.save(model));
            CHECK(rawInt(tmp.path(), kKeyCount) == 1);
        }
    }
}

TEST_CASE("a fresh model's monthly money saves and reloads, with no old key written") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        IncomePlan plan;
        plan.monthlyMoneyCents = 120050;
        plan.bills = {{"Rent", 65000}, {"Phone", 4550}};
        REQUIRE(model.setIncomePlan(plan));
        REQUIRE(store.save(model));
    }
    CHECK(rawInt(tmp.path(), "SELECT monthly_income_cents FROM income_plan") == 120050);
    CHECK(rawInt(tmp.path(), kKeyCount) == 0);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM fixed_bills") == 2);

    const BudgetModel loaded = reopen(tmp.path());
    CHECK(moneyOf(loaded) == std::optional<qint64>(120050));
    REQUIRE(loaded.incomePlan()->bills.size() == 2);
    CHECK(loaded.incomePlan()->bills.at(1).amountCents == 4550);
}

TEST_CASE("a plan with no monthly money saves as a NULL amount and reloads with none") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        IncomePlan plan;
        plan.bills = {{"Phone", 4000}};
        REQUIRE(model.setIncomePlan(plan));
        REQUIRE(store.save(model));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM income_plan WHERE monthly_income_cents IS NULL") == 1);
    const BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.incomePlan().has_value());
    CHECK_FALSE(moneyOf(loaded).has_value());
    CHECK(loaded.incomePlan()->billsCents() == 4000);
}

}  // TEST_SUITE
