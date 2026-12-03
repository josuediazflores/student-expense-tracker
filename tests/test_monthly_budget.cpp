// The monthly budget: what the student plans to spend each month. Model rules, saving and
// reloading it, and the Set up your month sheet's save, form and live lines.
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

MonthPlanEntry incomeEntry(const QString &income, const QVector<BillEntry> &bills,
                           const QString &budget) {
    MonthPlanEntry entry;
    entry.source = MoneySource::Income;
    entry.incomeText = income;
    entry.bills = bills;
    entry.monthlyBudgetText = budget;
    return entry;
}

MonthPlanEntry allowanceEntry(const QVector<BillEntry> &bills, const QString &budget,
                              const QString &incomeText = QString()) {
    MonthPlanEntry entry;
    entry.source = MoneySource::Allowance;
    entry.incomeText = incomeText;
    entry.bills = bills;
    entry.monthlyBudgetText = budget;
    return entry;
}

// Writes a file the store created, then puts one raw value under the monthly budget key.
QString fileWithRawMonthlyBudget(TempDir &tmp, const QString &value) {
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addBudget({"Food", 10000, QDate(2026, 12, 1), QDate(2026, 12, 31)}));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                    "('monthly_budget_cents', '%1')")
                         .arg(value)}));
    return tmp.path();
}
}  // namespace

TEST_SUITE("monthly budget") {

TEST_CASE("a new model has no monthly budget") {
    BudgetModel model;
    CHECK_FALSE(model.monthlyBudgetCents().has_value());
}

TEST_CASE("the model keeps a positive monthly budget and clears it with nullopt") {
    BudgetModel model;
    QString error;
    REQUIRE(model.setMonthlyBudgetCents(70000, &error));
    REQUIRE(model.monthlyBudgetCents().has_value());
    CHECK(*model.monthlyBudgetCents() == 70000);
    CHECK(model.setMonthlyBudgetCents(1));
    CHECK(*model.monthlyBudgetCents() == 1);

    REQUIRE(model.setMonthlyBudgetCents(std::nullopt));
    CHECK_FALSE(model.monthlyBudgetCents().has_value());
}

TEST_CASE("the model rejects a monthly budget of zero or less and keeps the old one") {
    BudgetModel model;
    REQUIRE(model.setMonthlyBudgetCents(70000));
    QString error;
    CHECK_FALSE(model.setMonthlyBudgetCents(0, &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.setMonthlyBudgetCents(-500, &error));
    CHECK_FALSE(error.isEmpty());
    REQUIRE(model.monthlyBudgetCents().has_value());
    CHECK(*model.monthlyBudgetCents() == 70000);

    BudgetModel empty;
    CHECK_FALSE(empty.setMonthlyBudgetCents(0));
    CHECK_FALSE(empty.monthlyBudgetCents().has_value());
}

TEST_CASE("a saved monthly budget is stored as integer text under its settings key") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.setMonthlyBudgetCents(70050));
        REQUIRE(store.save(model));
    }
    const QVector<QVariantList> rows =
        rawRows(tmp.path(), "SELECT value FROM app_settings WHERE key = 'monthly_budget_cents'");
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).at(0).toString() == "70050");
}

TEST_CASE("a monthly budget survives a save and reload, and clearing it survives too") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.setMonthlyBudgetCents(70050));
        REQUIRE(store.save(model));
    }
    BudgetModel loaded = reopen(tmp.path());
    REQUIRE(loaded.monthlyBudgetCents().has_value());
    CHECK(*loaded.monthlyBudgetCents() == 70050);

    {
        BudgetStore store(tmp.path());
        REQUIRE(store.load(loaded));
        REQUIRE(loaded.setMonthlyBudgetCents(std::nullopt));
        REQUIRE(store.save(loaded));
    }
    CHECK_FALSE(reopen(tmp.path()).monthlyBudgetCents().has_value());
}

TEST_CASE("a file with no monthly budget key loads as no monthly budget") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addBudget({"Food", 10000, QDate(2026, 12, 1), QDate(2026, 12, 31)}));
        REQUIRE(store.save(model));
    }
    BudgetModel loaded = reopen(tmp.path());
    CHECK_FALSE(loaded.monthlyBudgetCents().has_value());
    CHECK(loaded.budgets().size() == 1);

    // A file from an older build has no settings table yet and loads the same way.
    TempDir old;
    REQUIRE(writeRawDatabase(old.path(), 1, {}));
    CHECK_FALSE(reopen(old.path()).monthlyBudgetCents().has_value());
}

TEST_CASE("a saved monthly budget that is not a positive integer fails the load") {
    for (const QString &bad :
         {QString("abc"), QString("0"), QString("-5"), QString("12.5"), QString("")}) {
        CAPTURE(bad);
        TempDir tmp;
        fileWithRawMonthlyBudget(tmp, bad);

        BudgetStore store(tmp.path());
        BudgetModel model;
        // The model already holds something; a rejected load must leave all of it alone.
        REQUIRE(model.addBudget({"Rent", 5000, QDate(2026, 11, 1), QDate(2026, 11, 30)}));
        REQUIRE(model.setMonthlyBudgetCents(42000));
        QString error;
        CHECK_FALSE(store.load(model, &error));
        CHECK_FALSE(error.isEmpty());
        REQUIRE(model.monthlyBudgetCents().has_value());
        CHECK(*model.monthlyBudgetCents() == 42000);
        REQUIRE(model.budgets().size() == 1);
        CHECK(model.budgets().at(0).category == "Rent");
    }
}

TEST_CASE("a file whose monthly budget was rejected is not overwritten by a save") {
    TempDir tmp;
    fileWithRawMonthlyBudget(tmp, "abc");
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        CHECK_FALSE(store.load(model));
        CHECK_FALSE(store.save(model));
    }
    const QVector<QVariantList> rows =
        rawRows(tmp.path(), "SELECT value FROM app_settings WHERE key = 'monthly_budget_cents'");
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).at(0).toString() == "abc");
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM budgets") == 1);
}

TEST_CASE("deleting all data clears the monthly budget, in memory and on disk") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(allowanceEntry({}, "400")));
    REQUIRE(app.model.monthlyBudgetCents().has_value());

    REQUIRE(app.controller.deleteAllData());
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
    app.open();
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
}

TEST_CASE("month plan: the income path saves income, bills and the monthly budget together") {
    App app;
    CHECK(app.controller.needsIncomeSetup());
    REQUIRE(app.controller.saveMonthPlan(
        incomeEntry("1200", {{"Rent", "650"}, {"Phone", "45.50"}}, "350")));
    CHECK(app.lastMessage() == std::pair<QString, bool>("Monthly plan saved.", false));
    CHECK_FALSE(app.controller.needsIncomeSetup());

    REQUIRE(app.model.incomePlan().has_value());
    CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->billsCents() == 69550);
    REQUIRE(app.model.monthlyBudgetCents().has_value());
    CHECK(*app.model.monthlyBudgetCents() == 35000);

    app.open();  // reopen the file
    CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
    CHECK(app.model.incomePlan()->bills.size() == 2);
    CHECK(*app.model.monthlyBudgetCents() == 35000);
    CHECK_FALSE(app.controller.needsIncomeSetup());
}

TEST_CASE("month plan: the income path needs an income and saves nothing without one") {
    App app;
    CHECK_FALSE(app.controller.saveMonthPlan(incomeEntry("", {{"Rent", "650"}}, "350")));
    REQUIRE(app.messageCount() > 0);
    CHECK(app.lastMessage().second);  // an error
    CHECK_FALSE(app.lastMessage().first.isEmpty());
    CHECK_FALSE(app.model.incomePlan().has_value());
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
    CHECK(app.controller.needsIncomeSetup());

    app.open();
    CHECK_FALSE(app.model.incomePlan().has_value());
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
}

TEST_CASE("month plan: an allowance saves bills and the budget and never an income") {
    App app;
    // Income text typed before switching to Allowance must not be saved.
    REQUIRE(app.controller.saveMonthPlan(allowanceEntry({{"Phone", "40"}}, "400", "1500")));
    REQUIRE(app.model.incomePlan().has_value());
    CHECK_FALSE(app.model.incomePlan()->monthlyIncomeCents.has_value());
    CHECK(app.model.incomePlan()->billsCents() == 4000);
    CHECK(*app.model.monthlyBudgetCents() == 40000);
    CHECK_FALSE(app.controller.needsIncomeSetup());

    app.open();
    CHECK_FALSE(app.model.incomePlan()->monthlyIncomeCents.has_value());
    CHECK(app.controller.monthPlanForm().monthlyIncome.isEmpty());
}

TEST_CASE("month plan: an allowance with no bills still counts as answered") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(allowanceEntry({}, "400")));
    CHECK_FALSE(app.controller.needsIncomeSetup());
    CHECK(*app.model.monthlyBudgetCents() == 40000);
}

TEST_CASE("month plan: switching an income plan to an allowance drops the saved income") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(incomeEntry("1200", {{"Rent", "650"}}, "350")));
    REQUIRE(app.controller.saveMonthPlan(allowanceEntry({{"Rent", "650"}}, "350")));
    CHECK_FALSE(app.model.incomePlan()->monthlyIncomeCents.has_value());
    CHECK(app.controller.monthPlanForm().source == MoneySource::Allowance);
}

TEST_CASE("month plan: an empty monthly budget clears a saved one") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(incomeEntry("1200", {}, "350")));
    REQUIRE(app.model.monthlyBudgetCents().has_value());

    REQUIRE(app.controller.saveMonthPlan(incomeEntry("1200", {}, "")));
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
    app.open();
    CHECK_FALSE(app.model.monthlyBudgetCents().has_value());
    CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
}

TEST_CASE("month plan: a monthly budget that is not a positive amount saves nothing at all") {
    for (const QString &bad : {QString("abc"), QString("0"), QString("-5"), QString("0.00")}) {
        CAPTURE(bad);
        App app;
        REQUIRE(app.controller.saveMonthPlan(incomeEntry("1200", {{"Rent", "650"}}, "350")));
        const size_t before = app.messageCount();

        CHECK_FALSE(app.controller.saveMonthPlan(incomeEntry("2000", {{"Gym", "30"}}, bad)));
        REQUIRE(app.messageCount() > before);
        CHECK(app.lastMessage().second);
        // Income and bills are unchanged too, in memory and in the file.
        CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
        REQUIRE(app.model.incomePlan()->bills.size() == 1);
        CHECK(app.model.incomePlan()->bills.at(0).name == "Rent");
        CHECK(*app.model.monthlyBudgetCents() == 35000);
        app.open();
        CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
        CHECK(*app.model.monthlyBudgetCents() == 35000);
    }
}

TEST_CASE("month plan: a bill with no amount is left out, a bill with no name is an error") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(
        incomeEntry("1200", {{"Rent", "650"}, {"Utilities", ""}}, "350")));
    REQUIRE(app.model.incomePlan()->bills.size() == 1);
    CHECK(app.model.incomePlan()->bills.at(0).name == "Rent");

    const size_t before = app.messageCount();
    CHECK_FALSE(app.controller.saveMonthPlan(incomeEntry("900", {{"", "50"}}, "200")));
    REQUIRE(app.messageCount() > before);
    CHECK(app.lastMessage().second);
    CHECK(app.model.incomePlan()->monthlyIncomeCents == std::optional<qint64>(120000));
    CHECK(*app.model.monthlyBudgetCents() == 35000);
}

TEST_CASE("month plan: a failed save does not count as answering the setup") {
    App app;
    CHECK_FALSE(app.controller.saveMonthPlan(allowanceEntry({}, "abc")));
    CHECK(app.controller.needsIncomeSetup());
}

TEST_CASE("month plan form: the income path comes back as plain dollars") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(
        incomeEntry("1200", {{"Rent", "650.5"}, {"Phone", "45"}}, "350")));
    const MonthPlanForm form = app.controller.monthPlanForm();
    CHECK(form.source == MoneySource::Income);
    CHECK(form.monthlyIncome == "1200.00");
    REQUIRE(form.bills.size() == 2);
    CHECK(form.bills.at(0).name == "Rent");
    CHECK(form.bills.at(0).amount == "650.50");
    CHECK(form.bills.at(1).amount == "45.00");
    CHECK(form.monthlyBudget == "350.00");

    app.open();
    const MonthPlanForm again = app.controller.monthPlanForm();
    CHECK(again.source == MoneySource::Income);
    CHECK(again.monthlyIncome == "1200.00");
    CHECK(again.monthlyBudget == "350.00");
}

TEST_CASE("month plan form: an allowance comes back as an allowance with no income") {
    App app;
    REQUIRE(app.controller.saveMonthPlan(allowanceEntry({{"Phone", "40"}}, "400")));
    const MonthPlanForm form = app.controller.monthPlanForm();
    CHECK(form.source == MoneySource::Allowance);
    CHECK(form.monthlyIncome.isEmpty());
    CHECK(form.monthlyBudget == "400.00");
    REQUIRE(form.bills.size() == 1);
    CHECK(form.bills.at(0).amount == "40.00");
}

TEST_CASE("month plan form: nothing saved gives empty texts") {
    App app;
    const MonthPlanForm form = app.controller.monthPlanForm();
    CHECK(form.monthlyIncome.isEmpty());
    CHECK(form.monthlyBudget.isEmpty());
    CHECK(form.bills.isEmpty());
}

TEST_CASE("month plan savings: says what is saved each month") {
    App app;
    CHECK(app.controller.monthPlanSavings("1200", {{"Rent", "650"}}, "350") ==
          "You'd save $200.00 a month.");
    CHECK(app.controller.monthPlanSavings("1200.50", {}, "1000") ==
          "You'd save $200.50 a month.");
    // A budget that uses everything left after bills saves nothing, which is not an overshoot.
    CHECK(app.controller.monthPlanSavings("1200", {{"Rent", "650"}}, "550") ==
          "You'd save $0.00 a month.");
}

TEST_CASE("month plan savings: a budget above what is left after bills says by how much") {
    App app;
    CHECK(app.controller.monthPlanSavings("1200", {{"Rent", "650"}}, "600") ==
          "That's $50.00 more than you have after bills.");
}

TEST_CASE("month plan savings: no line without an income, a budget, or amounts that parse") {
    App app;
    CHECK(app.controller.monthPlanSavings("", {{"Rent", "650"}}, "350").isEmpty());
    CHECK(app.controller.monthPlanSavings("1200", {{"Rent", "650"}}, "").isEmpty());
    CHECK(app.controller.monthPlanSavings("abc", {}, "350").isEmpty());
    CHECK(app.controller.monthPlanSavings("1200", {}, "abc").isEmpty());
    CHECK(app.controller.monthPlanSavings("1200", {{"Rent", "abc"}}, "350").isEmpty());
}

TEST_CASE("suggested monthly budget: income minus bills as plain dollars") {
    App app;
    CHECK(app.controller.suggestedMonthlyBudget("1200", {{"Rent", "650"}}) == "550.00");
    CHECK(app.controller.suggestedMonthlyBudget("1200.50", {{"Rent", "650.25"}}) ==
          "550.25");
    CHECK(app.controller.suggestedMonthlyBudget("1200", {}) == "1200.00");
}

TEST_CASE("suggested monthly budget: nothing when bills take all of it or text does not parse") {
    App app;
    CHECK(app.controller.suggestedMonthlyBudget("650", {{"Rent", "650"}}).isEmpty());
    CHECK(app.controller.suggestedMonthlyBudget("600", {{"Rent", "650"}}).isEmpty());
    CHECK(app.controller.suggestedMonthlyBudget("", {{"Rent", "650"}}).isEmpty());
    CHECK(app.controller.suggestedMonthlyBudget("abc", {}).isEmpty());
    CHECK(app.controller.suggestedMonthlyBudget("1200", {{"Rent", "abc"}}).isEmpty());
}

TEST_CASE("month plan savings and suggested budget: empty when the amounts would overflow") {
    App app;
    const QString big = "92233720368547758.07";  // qint64 max cents
    const QVector<BillEntry> twoBig = {{"Rent", big}, {"Loan", big}};
    CHECK(app.controller.monthPlanSavings(big, twoBig, "1").isEmpty());
    CHECK(app.controller.suggestedMonthlyBudget(big, twoBig).isEmpty());
}

TEST_CASE("month plan savings: a huge budget is empty or the exact more-than-you-have line") {
    App app;
    const QString line = app.controller.monthPlanSavings("0.01", {}, "92233720368547758.07");
    CHECK((line.isEmpty() ||
           line == "That's $92,233,720,368,547,758.06 more than you have after bills."));
}

}  // TEST_SUITE
