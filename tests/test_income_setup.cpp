// The first-run income and fixed-bills setup: optional income, optional bills, skipping, and
// saving the plan beside the versioned tables.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <memory>
#include <limits>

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

    // Opens (or reopens) the file the way main() does.
    void open() {
        store.reset();
        model = BudgetModel();
        display = FakeDisplay();
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }

    const BudgetScreen &lastScreen() const { return display.screens.back(); }
    const std::pair<QString, bool> &lastMessage() const { return display.messages.back(); }
};
}  // namespace

TEST_CASE("Income plan: the model rejects bad amounts and nameless bills") {
    BudgetModel model;
    QString error;
    CHECK_FALSE(model.setIncomePlan({-1, {}}, &error));
    CHECK(error == "Monthly income cannot be negative.");
    CHECK_FALSE(model.setIncomePlan({std::nullopt, {{"  ", 100}}}, &error));
    CHECK(error == "Give each bill a name.");
    CHECK_FALSE(model.setIncomePlan({std::nullopt, {{"Rent", -5}}}, &error));
    CHECK(error == "Rent cannot be negative.");
    const qint64 max = std::numeric_limits<qint64>::max();
    CHECK_FALSE(model.setIncomePlan({std::nullopt, {{"Rent", max}, {"Phone", 1}}}, &error));
    CHECK(error == "Fixed bills add up to too much.");
    CHECK_FALSE(model.incomePlan().has_value());

    REQUIRE(model.setIncomePlan({120000, {{"  Rent ", 80000}}}, &error));
    CHECK(model.incomePlan()->bills.at(0).name == "Rent");
    CHECK(model.incomePlan()->billsCents() == 80000);
}

TEST_CASE("Income plan: amounts parse with their own label") {
    QString error;
    CHECK(BudgetModel::parseWholeCents("1200.50", "Monthly income", &error) == 120050);
    CHECK_FALSE(BudgetModel::parseWholeCents("12.345", "Monthly income", &error));
    CHECK(error == "Monthly income must be in whole cents.");
    CHECK_FALSE(BudgetModel::parseWholeCents("", "Rent", &error));
    CHECK(error == "Rent is required.");
    // The budget form keeps its existing wording.
    CHECK_FALSE(BudgetModel::parseBudgetAmount("", &error));
    CHECK(error == "Budget amount is required.");
}

TEST_CASE("Income setup: a new student is asked after their first budget, not at launch") {
    App app;
    CHECK(app.controller.needsIncomeSetup());
    CHECK(app.display.incomeSetupQuestions == 0);
    REQUIRE(app.controller.createBudget("Food", "100", QDate(2026, 11, 1), QDate(2026, 11, 30)));
    CHECK(app.display.incomeSetupQuestions == 1);
    // The new budget is shown first, then the question.
    CHECK(app.display.events.back() == 'I');
    REQUIRE(app.controller.createBudget("Rent", "500", QDate(2026, 11, 1), QDate(2026, 11, 30)));
    CHECK(app.display.incomeSetupQuestions == 1);
}

TEST_CASE("Income setup: a budget that is not added does not ask") {
    App app;
    CHECK_FALSE(app.controller.createBudget("Food", "abc", QDate(2026, 11, 1), QDate(2026, 11, 30)));
    CHECK(app.display.incomeSetupQuestions == 0);
}

TEST_CASE("Income setup: a student who answered is not asked at their first budget") {
    App app;
    REQUIRE(app.controller.skipIncomeSetup());
    REQUIRE(app.controller.createBudget("Food", "100", QDate(2026, 11, 1), QDate(2026, 11, 30)));
    CHECK(app.display.incomeSetupQuestions == 0);
}

TEST_CASE("Income setup: income minus fixed bills is what is left") {
    App app;
    REQUIRE(app.controller.saveIncomePlan(
        "1200", {{"Rent", "800"}, {"Utilities", ""}, {"Phone", "50.00"}}));
    CHECK(app.lastMessage() == std::pair<QString, bool>("Income and bills saved.", false));
    const BudgetScreen &screen = app.lastScreen();
    CHECK(screen.monthlyIncome == "$1,200.00");
    CHECK(screen.monthlyBills == "$850.00");
    CHECK(screen.leftAfterBills == "$350.00");
    CHECK_FALSE(screen.billsExceedIncome);
    // A suggested bill left without an amount is not saved.
    CHECK(app.model.incomePlan()->bills.size() == 2);
    CHECK_FALSE(app.controller.needsIncomeSetup());
}

TEST_CASE("Income setup: each fixed bill is listed with its amount, in entered order") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("", {{"Rent", "1250"}, {"Phone", "45.5"}}));
    const QVector<BillRow> &bills = app.lastScreen().bills;
    REQUIRE(bills.size() == 2);
    CHECK(bills.at(0).name == "Rent");
    CHECK(bills.at(0).amount == "$1,250.00");
    CHECK(bills.at(1).name == "Phone");
    CHECK(bills.at(1).amount == "$45.50");
    REQUIRE(app.controller.skipIncomeSetup());
    CHECK(app.lastScreen().bills.isEmpty());
}

TEST_CASE("Income setup: bills above income leave a negative amount") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("500", {{"Rent", "650.25"}}));
    CHECK(app.lastScreen().leftAfterBills == "-$150.25");
    CHECK(app.lastScreen().billsExceedIncome);
}

TEST_CASE("Income setup: both parts are optional") {
    SUBCASE("bills without income show no amount left") {
        App app;
        REQUIRE(app.controller.saveIncomePlan("  ", {{"Rent", "700"}}));
        CHECK(app.lastScreen().monthlyIncome.isEmpty());
        CHECK(app.lastScreen().monthlyBills == "$700.00");
        CHECK(app.lastScreen().leftAfterBills.isEmpty());
    }
    SUBCASE("income without bills is all left") {
        App app;
        REQUIRE(app.controller.saveIncomePlan("300", {{"Rent", ""}}));
        CHECK(app.lastScreen().monthlyBills.isEmpty());
        CHECK(app.lastScreen().leftAfterBills == "$300.00");
    }
}

TEST_CASE("Income setup: a bad entry is an error and saves nothing") {
    App app;
    CHECK_FALSE(app.controller.saveIncomePlan("12.345", {}));
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Monthly income must be in whole cents.", true));
    CHECK_FALSE(app.controller.saveIncomePlan("1000", {{"", "40"}}));
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Give each bill that has an amount a name.", true));
    CHECK_FALSE(app.controller.saveIncomePlan("1000", {{"Phone", "abc"}}));
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Enter a decimal dollar amount such as 12.99.", true));
    // The parser lets a negative through; the model's rule rejects it.
    CHECK_FALSE(app.controller.saveIncomePlan("-1", {}));
    CHECK(app.lastMessage() ==
          std::pair<QString, bool>("Monthly income cannot be negative.", true));
    CHECK_FALSE(app.controller.saveIncomePlan("1000", {{"Rent", "-3"}}));
    CHECK(app.lastMessage() == std::pair<QString, bool>("Rent cannot be negative.", true));
    CHECK_FALSE(app.model.incomePlan().has_value());
    CHECK(app.controller.needsIncomeSetup());
    app.store.reset();
}

TEST_CASE("Income setup: skipping is remembered and shows no plan") {
    App app;
    REQUIRE(app.controller.skipIncomeSetup());
    CHECK_FALSE(app.lastMessage().second);
    CHECK(app.lastScreen().monthlyIncome.isEmpty());
    CHECK(app.lastScreen().monthlyBills.isEmpty());
    CHECK(app.lastScreen().leftAfterBills.isEmpty());

    app.open();
    CHECK_FALSE(app.controller.needsIncomeSetup());
    CHECK(app.display.incomeSetupQuestions == 0);
}

TEST_CASE("Income setup: opening the app never asks, even with data") {
    App app;
    REQUIRE(app.controller.createBudget("Food", "100", QDate(2026, 11, 1), QDate(2026, 11, 30)));
    app.open();
    CHECK(app.display.incomeSetupQuestions == 0);
}

TEST_CASE("Income setup: the plan is saved and fills the form again") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("1200.5", {{"Rent", "800"}, {"Phone", "45.9"}}));
    app.open();
    CHECK(app.display.incomeSetupQuestions == 0);
    CHECK(app.lastScreen().leftAfterBills == "$354.60");
    const IncomeForm form = app.controller.incomeForm();
    CHECK(form.monthlyIncome == "1200.50");
    REQUIRE(form.bills.size() == 2);
    CHECK(form.bills.at(1).name == "Phone");
    CHECK(form.bills.at(1).amount == "45.90");

    // Editing replaces the plan, including dropping the income.
    REQUIRE(app.controller.saveIncomePlan("", {{"Rent", "900"}}));
    app.open();
    CHECK(app.controller.incomeForm().monthlyIncome.isEmpty());
    CHECK(app.lastScreen().monthlyBills == "$900.00");
}

TEST_CASE("Income setup: a file from an older build gains the tables and is upgraded as before") {
    TempDir tmp;
    REQUIRE(writeRawDatabase(tmp.path(), 1, {}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    CHECK_FALSE(model.incomePlan().has_value());
    REQUIRE(model.setIncomePlan({50000, {{"Rent", 40000}}}));
    REQUIRE(store.save(model));
    CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);
    CHECK(rawInt(tmp.path(), "SELECT monthly_income_cents FROM income_plan") == 50000);
}

TEST_CASE("Income setup: a saved bill that is not whole cents is rejected") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("100", {{"Rent", "50"}}));
    app.store.reset();
    REQUIRE(rawExec(app.tmp.path(), {"UPDATE fixed_bills SET amount_cents = 12.5"}));
    BudgetStore store(app.tmp.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK(error == "The saved income and bills were rejected. A bill is not whole cents.");
}

TEST_CASE("This month: with an income it is income minus bills minus this month's spending") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("1200", {{"Rent", "800"}, {"Phone", "45"}}));
    CHECK(app.lastScreen().leftThisMonth == "$355.00");
    CHECK(app.lastScreen().monthSpending == "$0.00");

    const QDate today = QDate::currentDate();
    REQUIRE(app.controller.addExpense("20.50", today));
    // Last month's spending came out of last month's income.
    REQUIRE(app.controller.addExpense("99", QDate(today.year(), today.month(), 1).addDays(-1)));
    CHECK(app.lastScreen().leftThisMonth == "$334.50");
    CHECK(app.lastScreen().monthSpending == "$20.50");
}

TEST_CASE("This month: bills above income start the month negative") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("500", {{"Rent", "650"}}));
    CHECK(app.lastScreen().leftThisMonth == "-$150.00");
    CHECK(app.lastScreen().monthSpendingPercent == 0);
    REQUIRE(app.controller.addExpense("5", QDate::currentDate()));
    CHECK(app.lastScreen().leftThisMonth == "-$155.00");
    CHECK(app.lastScreen().monthSpendingPercent == 100);
}

TEST_CASE("This month: the budget totals are not changed by an income") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("1200", {{"Rent", "800"}}));
    REQUIRE(app.controller.createBudget("Food", "100", QDate::currentDate(),
                                        QDate::currentDate()));
    REQUIRE(app.controller.addExpense("30", QDate::currentDate(), "Food"));
    CHECK(app.lastScreen().totalBudget == "$100.00");
    CHECK(app.lastScreen().totalSpending == "$30.00");
    CHECK(app.lastScreen().remaining == "$70.00");
    CHECK(app.lastScreen().leftThisMonth == "$370.00");
}

TEST_CASE("This month: without an income it is empty") {
    SUBCASE("skipped") {
        App app;
        REQUIRE(app.controller.skipIncomeSetup());
        CHECK(app.lastScreen().leftThisMonth.isEmpty());
        CHECK(app.lastScreen().monthSpending.isEmpty());
    }
    SUBCASE("bills only") {
        App app;
        REQUIRE(app.controller.saveIncomePlan("", {{"Rent", "700"}}));
        CHECK(app.lastScreen().leftThisMonth.isEmpty());
    }
}

TEST_CASE("Income setup: deleting all data removes the plan so the next first budget asks again") {
    App app;
    REQUIRE(app.controller.saveIncomePlan("1200", {{"Rent", "800"}}));
    REQUIRE(app.controller.deleteAllData());
    CHECK(app.lastScreen().monthlyIncome.isEmpty());
    CHECK(app.controller.needsIncomeSetup());
    app.store.reset();
    CHECK(rawInt(app.tmp.path(), "SELECT COUNT(*) FROM income_plan") == 0);
    CHECK(rawInt(app.tmp.path(), "SELECT COUNT(*) FROM fixed_bills") == 0);
}
