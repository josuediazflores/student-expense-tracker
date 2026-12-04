// Saved data for the Quarter budget period (docs/plans/quarter-budget.md, "Saving"). The period
// lives in four app_settings keys: budget_period ("quarter"; absent means Monthly),
// quarter_money_cents, custom_period_start and custom_period_end (yyyy-MM-dd). A save deletes each
// key whose value is the default; a load rejects bad values with a message that starts
// "The saved budget period was rejected. ". Every file is a real SQLite file in a temp dir; bad
// rows are written with raw SQL so the fixtures do not depend on the code under test.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>
#include <utility>
#include <vector>

using namespace persistence_test;

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

BudgetPeriodPlan quarterPlan(std::optional<qint64> money, const QDate &start = QDate(),
                             const QDate &end = QDate()) {
    BudgetPeriodPlan plan;
    plan.kind = BudgetPeriodKind::Quarter;
    plan.quarterMoneyCents = money;
    plan.customStart = start;
    plan.customEnd = end;
    return plan;
}

// A current-version file with nothing in it, made by the store itself.
void makeCurrentFile(TempDir &tmp) {
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(store.save(model));
}

void putSetting(TempDir &tmp, const QString &key, const QString &value) {
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) "
                                                "VALUES('%1', '%2')")
                                     .arg(key, value)}));
}

int keyCount(TempDir &tmp, const QString &key) {
    return rawInt(tmp.path(),
                  QStringLiteral("SELECT COUNT(*) FROM app_settings WHERE key = '%1'").arg(key));
}

QString valueOf(TempDir &tmp, const QString &key) {
    const QVector<QVariantList> rows = rawRows(
        tmp.path(), QStringLiteral("SELECT value FROM app_settings WHERE key = '%1'").arg(key));
    return rows.isEmpty() ? QString() : rows.at(0).at(0).toString();
}

int periodKeyCount(TempDir &tmp) {
    return rawInt(tmp.path(),
                  "SELECT COUNT(*) FROM app_settings WHERE key IN ('budget_period', "
                  "'quarter_money_cents', 'custom_period_start', 'custom_period_end')");
}

void saveWith(TempDir &tmp, const BudgetPeriodPlan &plan) {
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    QString error;
    REQUIRE_MESSAGE(model.setPeriodPlan(plan, &error), error.toStdString());
    REQUIRE(store.save(model));
}
}  // namespace

TEST_SUITE("quarter period saved data") {

TEST_CASE("the kind, the quarter money and the custom dates round trip through save and load") {
    TempDir tmp;
    saveWith(tmp, quarterPlan(123456, d(2027, 6, 11), d(2027, 9, 20)));

    CHECK(valueOf(tmp, "budget_period") == "quarter");
    CHECK(valueOf(tmp, "quarter_money_cents") == "123456");
    CHECK(valueOf(tmp, "custom_period_start") == "2027-06-11");
    CHECK(valueOf(tmp, "custom_period_end") == "2027-09-20");

    const BudgetModel model = reopen(tmp.path());
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Quarter);
    CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(123456));
    CHECK(model.periodPlan().customStart == d(2027, 6, 11));
    CHECK(model.periodPlan().customEnd == d(2027, 9, 20));
}

TEST_CASE("quarter money of $0 is saved and loaded, not treated as empty") {
    TempDir tmp;
    saveWith(tmp, quarterPlan(0));
    CHECK(valueOf(tmp, "quarter_money_cents") == "0");
    CHECK(reopen(tmp.path()).periodPlan().quarterMoneyCents == std::optional<qint64>(0));
}

TEST_CASE("quarter money is kept when the kind is Monthly, with no budget_period row") {
    TempDir tmp;
    BudgetPeriodPlan plan;
    plan.quarterMoneyCents = 50000;  // Monthly kind, money saved for later
    saveWith(tmp, plan);

    CHECK(keyCount(tmp, "budget_period") == 0);
    CHECK(valueOf(tmp, "quarter_money_cents") == "50000");
    const BudgetModel model = reopen(tmp.path());
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Monthly);
    CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(50000));
}

TEST_CASE("saving Monthly with no quarter money and no dates leaves none of the four rows") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(store.save(model));
    }
    CHECK(periodKeyCount(tmp) == 0);

    // And a plan that had all four, saved again as the default, loses them all.
    saveWith(tmp, quarterPlan(123456, d(2027, 6, 11), d(2027, 9, 20)));
    REQUIRE(periodKeyCount(tmp) == 4);
    saveWith(tmp, BudgetPeriodPlan());
    CHECK(periodKeyCount(tmp) == 0);
}

TEST_CASE("a file with no period keys loads as Monthly with nothing set") {
    TempDir tmp;
    makeCurrentFile(tmp);
    const BudgetModel model = reopen(tmp.path());
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Monthly);
    CHECK_FALSE(model.periodPlan().quarterMoneyCents.has_value());
    CHECK_FALSE(model.periodPlan().customStart.isValid());
    CHECK_FALSE(model.periodPlan().customEnd.isValid());
}

TEST_CASE("setBudgetPeriod through a controller survives closing and reopening the file") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        BudgetController controller(model);
        FakeDisplay display;
        controller.setStore(&store);
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
        REQUIRE(controller.setBudgetPeriod(BudgetPeriodKind::Quarter));
    }
    CHECK(valueOf(tmp, "budget_period") == "quarter");
    CHECK(reopen(tmp.path()).periodPlan().kind == BudgetPeriodKind::Quarter);
}

TEST_CASE("Delete Data clears the period rows and the period plan in memory and in the file") {
    TempDir tmp;
    auto store = std::make_unique<BudgetStore>(tmp.path());
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setStore(store.get());
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    QString error;
    REQUIRE_MESSAGE(model.setPeriodPlan(quarterPlan(123456, d(2027, 6, 11), d(2027, 9, 20)), &error),
                    error.toStdString());
    REQUIRE(controller.setBudgetPeriod(BudgetPeriodKind::Quarter));  // saves the whole model
    REQUIRE(periodKeyCount(tmp) == 4);

    REQUIRE_MESSAGE(controller.deleteAllData(&error), error.toStdString());
    CHECK(model.periodPlan().kind == BudgetPeriodKind::Monthly);
    CHECK_FALSE(model.periodPlan().quarterMoneyCents.has_value());
    CHECK_FALSE(model.periodPlan().customStart.isValid());
    CHECK(periodKeyCount(tmp) == 0);

    controller.setStore(nullptr);
    store.reset();
    CHECK(reopen(tmp.path()).periodPlan().kind == BudgetPeriodKind::Monthly);
}

TEST_CASE("bad saved period values fail the load with a clear message and leave the model alone") {
    struct Bad {
        const char *why;
        std::vector<std::pair<QString, QString>> rows;
    };
    const std::vector<Bad> bad = {
        {"money with a fraction", {{"quarter_money_cents", "12.5"}}},
        {"money that is not a number", {{"quarter_money_cents", "abc"}}},
        {"negative money", {{"quarter_money_cents", "-5"}}},
        {"an unknown period", {{"budget_period", "weekly"}}},
        {"only a custom start", {{"custom_period_start", "2026-12-01"}}},
        {"only a custom end", {{"custom_period_end", "2027-01-01"}}},
        {"a bad date", {{"custom_period_start", "2026-13-45"}, {"custom_period_end", "2027-01-01"}}},
        {"an end before the start",
         {{"custom_period_start", "2027-01-02"}, {"custom_period_end", "2027-01-01"}}},
        {"dates over 366 days",
         {{"custom_period_start", "2027-06-11"}, {"custom_period_end", "2028-06-11"}}},
    };

    for (const Bad &row : bad) {
        CAPTURE(row.why);
        TempDir tmp;
        makeCurrentFile(tmp);
        for (const auto &setting : row.rows) putSetting(tmp, setting.first, setting.second);

        BudgetStore store(tmp.path());
        BudgetModel model;
        QString addError;
        REQUIRE(model.addExpense("12", d(2026, 10, 1), QString(), &addError));
        REQUIRE(model.setPeriodPlan(quarterPlan(777), &addError));  // what a rejected load must keep

        QString error;
        CHECK_FALSE(store.load(model, &error));
        CHECK(error.startsWith("The saved budget period was rejected. "));
        CHECK(model.periodPlan().kind == BudgetPeriodKind::Quarter);
        CHECK(model.periodPlan().quarterMoneyCents == std::optional<qint64>(777));
        CHECK_FALSE(model.periodPlan().customStart.isValid());
        CHECK(model.expenses().size() == 1);
    }
}

}  // TEST_SUITE
