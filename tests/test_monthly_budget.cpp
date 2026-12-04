// The Set up your month sheet's save rules around the one monthly amount: how bills are read,
// replacing and clearing a saved plan, and deleting everything. The amount itself, the left to
// budget formula and the live line are in test_monthly_money.cpp; old files are in
// test_monthly_money_saved_data.cpp. There is no separate monthly budget any more.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <memory>

using namespace persistence_test;

namespace {
// The app's wiring order: store, display, then loadSaved().
struct App {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    App() { open(); }

    void open() {
        store.reset();
        model = BudgetModel();
        display = FakeDisplay();
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }

    const std::pair<QString, bool> &lastMessage() const { return display.messages.back(); }
    size_t messageCount() const { return display.messages.size(); }
};

MonthPlanEntry entry(const QString &money, const QVector<BillEntry> &bills = {}) {
    MonthPlanEntry e;
    e.moneyText = money;
    e.bills = bills;
    return e;
}
}  // namespace

TEST_SUITE("month plan") {

TEST_CASE("month plan: saving again replaces the amount and the bills") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}, {"Phone", "45"}})));
    REQUIRE(app.controller.saveMonthPlan(entry("900", {{"Rent", "600"}})));
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(90000));
    REQUIRE(app.model.incomePlan()->bills.size() == 1);
    CHECK(app.model.incomePlan()->bills.at(0).amountCents == 60000);

    app.open();
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(90000));
    CHECK(app.model.incomePlan()->bills.size() == 1);
}

TEST_CASE("month plan: a bill with no amount is left out, a bill with no name is an error") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}, {"Utilities", ""}})));
    REQUIRE(app.model.incomePlan()->bills.size() == 1);
    CHECK(app.model.incomePlan()->bills.at(0).name == "Rent");

    const size_t before = app.messageCount();
    CHECK_FALSE(app.controller.saveMonthPlan(entry("900", {{"", "50"}})));
    REQUIRE(app.messageCount() > before);
    CHECK(app.lastMessage().second);
    CHECK(app.lastMessage().first == "Give each bill that has an amount a name.");
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
}

TEST_CASE("month plan: a bill amount that does not parse saves nothing at all") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}})));
    const size_t before = app.messageCount();

    CHECK_FALSE(app.controller.saveMonthPlan(entry("2000", {{"Gym", "abc"}})));
    REQUIRE(app.messageCount() > before);
    CHECK(app.lastMessage().second);
    // The good amount typed beside the bad bill is not saved either.
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->bills.size() == 1);
    app.open();
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));
}

TEST_CASE("month plan: bills with no monthly money still count as answering the setup") {
    App app;
    CHECK(app.controller.needsIncomeSetup());
    REQUIRE(app.controller.saveMonthPlan(entry("", {{"Phone", "40"}})));
    CHECK_FALSE(app.controller.needsIncomeSetup());
    CHECK_FALSE(app.model.incomePlan()->monthlyMoneyCents.has_value());
    CHECK(app.model.incomePlan()->billsCents() == 4000);
}

TEST_CASE("month plan: deleting all data clears the monthly money, in memory and on disk") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("400", {{"Phone", "40"}})));
    REQUIRE(app.model.incomePlan().has_value());

    REQUIRE(app.controller.deleteAllData());
    CHECK_FALSE(app.model.incomePlan().has_value());
    CHECK(app.controller.needsIncomeSetup());
    app.open();
    CHECK_FALSE(app.model.incomePlan().has_value());
    CHECK(app.controller.monthPlanForm().monthlyMoney.isEmpty());
}

TEST_CASE("month plan: the first save after an old file loads drops its old monthly budget key") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(entry("1200", {{"Rent", "650"}})));
    app.store.reset();
    REQUIRE(rawExec(app.tmp.path(), {"INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                     "('monthly_budget_cents', '70000')"}));
    app.open();
    // The income wins over the old monthly budget.
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(120000));

    REQUIRE(app.controller.saveMonthPlan(entry("1300", {{"Rent", "650"}})));
    CHECK(rawInt(app.tmp.path(),
                 "SELECT COUNT(*) FROM app_settings WHERE key = 'monthly_budget_cents'") == 0);
    app.open();
    CHECK(app.model.incomePlan()->monthlyMoneyCents == std::optional<qint64>(130000));
}

}  // TEST_SUITE
