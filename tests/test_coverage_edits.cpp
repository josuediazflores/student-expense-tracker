// Coverage for edits saved through the controller: the quarter budget period's money and dates,
// an expense's fields, and budgets after a rejected create or update are all written to the
// file and read back by a fresh app. Each case releases the first store before reopening.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetPeriod.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QStringList>

#include <memory>

using namespace persistence_test;

namespace {
struct CoverageMoneySession {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    explicit CoverageMoneySession(const QString &path) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(QDate(2027, 6, 15)));
    }
};

QString coverageSetting(const QString &path, const QString &key) {
    const QVector<QVariantList> rows =
        rawRows(path, QStringLiteral("SELECT value FROM app_settings WHERE key = '%1'").arg(key));
    return rows.size() == 1 ? rows.at(0).at(0).toString() : QStringLiteral("<%1 rows>").arg(rows.size());
}

MonthPlanEntry coverageQuarterEntry(const QString &money, const QDate &start, const QDate &end) {
    MonthPlanEntry entry;
    entry.quarter = QuarterPlanEntry{money, start, end};
    return entry;
}
}  // namespace

TEST_CASE("Budget period: a changed quarter money and custom dates replace the old ones after the app restarts") {
    TempDir tmp;
    {
        CoverageMoneySession first(tmp.path());
        REQUIRE(first.controller.saveMonthPlan(
            coverageQuarterEntry("3000", QDate(2027, 6, 11), QDate(2027, 9, 20))));
        REQUIRE(first.controller.setBudgetPeriod(BudgetPeriodKind::Quarter));
    }
    CHECK(coverageSetting(tmp.path(), "quarter_money_cents") == QStringLiteral("300000"));
    CHECK(coverageSetting(tmp.path(), "custom_period_start") == QStringLiteral("2027-06-11"));
    {
        CoverageMoneySession second(tmp.path());
        REQUIRE(second.model.periodPlan().quarterMoneyCents == std::optional<qint64>(300000));
        REQUIRE(second.controller.saveMonthPlan(
            coverageQuarterEntry("2500", QDate(2027, 7, 1), QDate(2027, 9, 30))));
    }
    // One row per key, each holding only the new value.
    CHECK(coverageSetting(tmp.path(), "budget_period") == QStringLiteral("quarter"));
    CHECK(coverageSetting(tmp.path(), "quarter_money_cents") == QStringLiteral("250000"));
    CHECK(coverageSetting(tmp.path(), "custom_period_start") == QStringLiteral("2027-07-01"));
    CHECK(coverageSetting(tmp.path(), "custom_period_end") == QStringLiteral("2027-09-30"));

    const BudgetModel reloaded = reopen(tmp.path());
    CHECK(reloaded.periodPlan().kind == BudgetPeriodKind::Quarter);
    CHECK(reloaded.periodPlan().quarterMoneyCents == std::optional<qint64>(250000));
    CHECK(reloaded.periodPlan().customStart == QDate(2027, 7, 1));
    CHECK(reloaded.periodPlan().customEnd == QDate(2027, 9, 30));
}

TEST_CASE("Expenses: an edited expense keeps its new amount, date, category and tags after the app restarts") {
    TempDir tmp;
    {
        CoverageMoneySession first(tmp.path());
        REQUIRE(first.controller.addExpense("10", QDate(2027, 6, 1), "Groceries", {"a"}));
        REQUIRE(first.controller.updateExpense(0, "12.50", QDate(2027, 6, 2), "Dining out", {"b"}));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 1);  // edited in place
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 1);
    const Expense &e = reloaded.expenses().at(0);
    CHECK(e.amountCents.toString() == QStringLiteral("1250"));  // $12.50 held as cents
    CHECK(e.date == QDate(2027, 6, 2));
    CHECK(e.category == QStringLiteral("Dining out"));
    CHECK(e.tags == QStringList{QStringLiteral("b")});
}

TEST_CASE("Budgets: a rejected create saves nothing, and a valid create afterwards is the only budget after restart") {
    TempDir tmp;
    {
        CoverageMoneySession first(tmp.path());
        CHECK_FALSE(first.controller.createBudget("Food", "abc", QDate(2027, 6, 1), QDate(2027, 6, 30)));
        CHECK(first.model.budgets().isEmpty());
        CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM budgets") == 0);
        CHECK(first.controller.createBudget("Food", "100", QDate(2027, 6, 1), QDate(2027, 6, 30)));
    }
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.budgets().size() == 1);
    CHECK(reloaded.budgets().at(0).category == QStringLiteral("Food"));
    CHECK(reloaded.budgets().at(0).amountCents == 10000);
}

TEST_CASE("Budgets: an update with a negative amount is refused, and a valid update afterwards persists") {
    TempDir tmp;
    {
        CoverageMoneySession first(tmp.path());
        REQUIRE(first.controller.createBudget("Food", "100", QDate(2027, 6, 1), QDate(2027, 6, 30)));
        REQUIRE(first.controller.createBudget("Fun", "50", QDate(2027, 7, 1), QDate(2027, 7, 31)));
        // A negative amount is refused and the saved amount stays the original, in memory and on disk.
        CHECK_FALSE(first.controller.updateBudget(0, "Food", "-5", QDate(2027, 6, 1), QDate(2027, 6, 30)));
        CHECK(first.model.budgets().at(0).amountCents == 10000);
        CHECK(rawInt(tmp.path(), "SELECT amount_cents FROM budgets WHERE category = 'Food'") == 10000);
        CHECK(first.controller.updateBudget(0, "Food", "120", QDate(2027, 6, 1), QDate(2027, 6, 30)));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM budgets") == 2);
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.budgets().size() == 2);
    qint64 foodCents = 0;
    for (const Budget &b : reloaded.budgets())
        if (b.category == QStringLiteral("Food")) foodCents = b.amountCents;
    CHECK(foodCents == 12000);
}
