// Due days on fixed bills: the Model's nextDueDate and its 1-31 rule, the controller's parsing
// of the typed day (saveIncomePlan, saveMonthPlan, and the forms that fill it back), and the
// saved file (a round trip, a bad saved value, and an older file with no due_day column).
// Every date is fixed in 2026-2028; the files are real SQLite files in a temp dir.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

using namespace persistence_test;

namespace {
QDate d(int year, int month, int day) { return QDate(year, month, day); }

FixedBill bill(const QString &name, qint64 cents, std::optional<int> dueDay = std::nullopt) {
    FixedBill result;
    result.name = name;
    result.amountCents = cents;
    result.dueDay = dueDay;
    return result;
}

IncomePlan planOf(QVector<FixedBill> bills) {
    IncomePlan plan;
    plan.monthlyMoneyCents = 120000;
    plan.bills = bills;
    return plan;
}

// A controller on a model and a fake display, like the app wires them.
struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Wired() { controller.setDisplay(&display); }

    // The last message shown, as text; empty when none.
    QString lastMessage() const {
        return display.messages.empty() ? QString() : display.messages.back().first;
    }
    bool lastWasError() const { return !display.messages.empty() && display.messages.back().second; }
};

// A current-version file with no plan, made by the store itself.
void makeCurrentFile(TempDir &tmp) {
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(store.save(model));
}
}  // namespace

// ---- nextDueDate ----------------------------------------------------------------------

TEST_CASE("nextDueDate: every due day 1 to 31 lands on that day in a 31-day month") {
    for (int day = 1; day <= 31; ++day) {
        CAPTURE(day);
        CHECK(nextDueDate(day, d(2026, 12, 1)) == d(2026, 12, day));
    }
}

TEST_CASE("nextDueDate: a due day equal to today is today, and a later one is this month") {
    CHECK(nextDueDate(3, d(2026, 12, 3)) == d(2026, 12, 3));
    CHECK(nextDueDate(4, d(2026, 12, 3)) == d(2026, 12, 4));
    CHECK(nextDueDate(31, d(2026, 12, 3)) == d(2026, 12, 31));
}

TEST_CASE("nextDueDate: a due day that passed rolls to next month, December into January") {
    CHECK(nextDueDate(2, d(2026, 12, 3)) == d(2027, 1, 2));
    CHECK(nextDueDate(5, d(2026, 11, 20)) == d(2026, 12, 5));
    CHECK(nextDueDate(5, d(2026, 12, 20)) == d(2027, 1, 5));
    CHECK(nextDueDate(1, d(2026, 12, 31)) == d(2027, 1, 1));
    CHECK(nextDueDate(10, d(2027, 1, 15)) == d(2027, 2, 10));
}

TEST_CASE("nextDueDate: short months clamp the due day to the month's last day") {
    // 30-day month.
    CHECK(nextDueDate(31, d(2026, 11, 10)) == d(2026, 11, 30));
    CHECK(nextDueDate(30, d(2026, 11, 10)) == d(2026, 11, 30));
    // February 2027 has 28 days.
    CHECK(nextDueDate(29, d(2027, 2, 1)) == d(2027, 2, 28));
    CHECK(nextDueDate(30, d(2027, 2, 1)) == d(2027, 2, 28));
    CHECK(nextDueDate(31, d(2027, 2, 1)) == d(2027, 2, 28));
    // February 2028 is a leap year with 29.
    CHECK(nextDueDate(28, d(2028, 2, 1)) == d(2028, 2, 28));
    CHECK(nextDueDate(29, d(2028, 2, 1)) == d(2028, 2, 29));
    CHECK(nextDueDate(30, d(2028, 2, 1)) == d(2028, 2, 29));
    CHECK(nextDueDate(31, d(2028, 2, 1)) == d(2028, 2, 29));
}

TEST_CASE("nextDueDate: short months also clamp when the due day rolls into them") {
    // Jan 30 has passed on Jan 31, so the next one is in February, clamped to its last day.
    CHECK(nextDueDate(30, d(2027, 1, 31)) == d(2027, 2, 28));
    CHECK(nextDueDate(31, d(2027, 1, 31)) == d(2027, 1, 31));
    // A clamped day equal to today is today: the 31st on Feb 28 is due that day.
    CHECK(nextDueDate(31, d(2027, 2, 28)) == d(2027, 2, 28));
    // The 31st has passed in a 30-day month only after its last day, so April's 30th stays put.
    CHECK(nextDueDate(31, d(2027, 4, 30)) == d(2027, 4, 30));
    CHECK(nextDueDate(31, d(2027, 3, 5)) == d(2027, 3, 31));
}

// ---- The Model ------------------------------------------------------------------------

TEST_CASE("setIncomePlan keeps each bill's due day, or none") {
    BudgetModel model;
    QString error;
    REQUIRE(model.setIncomePlan(
        planOf({bill("Rent", 65000, 1), bill("Phone", 4550, 31), bill("Netflix", 1599)}), &error));

    REQUIRE(model.incomePlan().has_value());
    const QVector<FixedBill> &bills = model.incomePlan()->bills;
    REQUIRE(bills.size() == 3);
    CHECK(bills.at(0).dueDay == std::optional<int>(1));
    CHECK(bills.at(1).dueDay == std::optional<int>(31));
    CHECK_FALSE(bills.at(2).dueDay.has_value());
}

TEST_CASE("setIncomePlan rejects a due day of 0 or 32 and keeps the old plan") {
    for (const int bad : {0, 32, -1}) {
        CAPTURE(bad);
        BudgetModel model;
        REQUIRE(model.setIncomePlan(planOf({bill("Phone", 4550, 3)})));

        QString error;
        CHECK_FALSE(model.setIncomePlan(planOf({bill("Rent", 65000, bad)}), &error));
        CHECK(error == "Rent's due day must be from 1 to 31.");
        REQUIRE(model.incomePlan().has_value());
        REQUIRE(model.incomePlan()->bills.size() == 1);
        CHECK(model.incomePlan()->bills.at(0).name == "Phone");
        CHECK(model.incomePlan()->bills.at(0).dueDay == std::optional<int>(3));
    }
}

// ---- The controller -------------------------------------------------------------------

TEST_CASE("saveIncomePlan parses an empty, a middle and a last due day") {
    Wired w;
    REQUIRE(w.controller.saveIncomePlan(
        "1200", {BillEntry{"Netflix", "15", ""}, BillEntry{"Rent", "650", "5"},
                 BillEntry{"Phone", "45", "31"}}));

    const QVector<FixedBill> &bills = w.model.incomePlan()->bills;
    REQUIRE(bills.size() == 3);
    CHECK_FALSE(bills.at(0).dueDay.has_value());
    CHECK(bills.at(1).dueDay == std::optional<int>(5));
    CHECK(bills.at(2).dueDay == std::optional<int>(31));
}

TEST_CASE("saveIncomePlan rejects a due day outside 1 to 31 or not a number, and saves nothing") {
    for (const char *bad : {"0", "32", "abc"}) {
        CAPTURE(bad);
        Wired w;
        CHECK_FALSE(w.controller.saveIncomePlan("1200", {BillEntry{"Rent", "650", bad}}));
        CHECK(w.lastMessage() == "Enter a due day from 1 to 31 for Rent.");
        CHECK(w.lastWasError());
        CHECK_FALSE(w.model.incomePlan().has_value());
    }
}

TEST_CASE("saveMonthPlan parses an empty, a middle and a last due day") {
    Wired w;
    MonthPlanEntry entry;
    entry.moneyText = "1200";
    entry.bills = {BillEntry{"Netflix", "15", ""}, BillEntry{"Rent", "650", "5"},
                   BillEntry{"Phone", "45", "31"}};
    REQUIRE(w.controller.saveMonthPlan(entry));

    const QVector<FixedBill> &bills = w.model.incomePlan()->bills;
    REQUIRE(bills.size() == 3);
    CHECK_FALSE(bills.at(0).dueDay.has_value());
    CHECK(bills.at(1).dueDay == std::optional<int>(5));
    CHECK(bills.at(2).dueDay == std::optional<int>(31));
}

TEST_CASE("saveMonthPlan rejects a bad due day with the bill's name, and saves nothing") {
    for (const char *bad : {"0", "32", "abc"}) {
        CAPTURE(bad);
        Wired w;
        MonthPlanEntry entry;
        entry.moneyText = "1200";
        entry.bills = {BillEntry{"Phone", "45", "3"}, BillEntry{"Rent", "650", bad}};
        CHECK_FALSE(w.controller.saveMonthPlan(entry));
        CHECK(w.lastMessage() == "Enter a due day from 1 to 31 for Rent.");
        CHECK(w.lastWasError());
        CHECK_FALSE(w.model.incomePlan().has_value());
    }
}

TEST_CASE("the forms give the typed due day back: the number as text, or empty") {
    Wired w;
    MonthPlanEntry entry;
    entry.moneyText = "1200";
    entry.bills = {BillEntry{"Rent", "650", "5"}, BillEntry{"Netflix", "15", ""}};
    REQUIRE(w.controller.saveMonthPlan(entry));

    const MonthPlanForm month = w.controller.monthPlanForm();
    REQUIRE(month.bills.size() == 2);
    CHECK(month.bills.at(0).dueDay == "5");
    CHECK(month.bills.at(1).dueDay == "");

    const IncomeForm income = w.controller.incomeForm();
    REQUIRE(income.bills.size() == 2);
    CHECK(income.bills.at(0).dueDay == "5");
    CHECK(income.bills.at(1).dueDay == "");
}

// ---- The saved file -------------------------------------------------------------------

TEST_CASE("a saved file round trip keeps each bill's due day") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.setIncomePlan(
            planOf({bill("Rent", 65000, 5), bill("Netflix", 1599), bill("Phone", 4550, 31)})));
        REQUIRE(store.save(model));
    }

    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.incomePlan().has_value());
    const QVector<FixedBill> &bills = reloaded.incomePlan()->bills;
    REQUIRE(bills.size() == 3);
    CHECK(bills.at(0).name == "Rent");
    CHECK(bills.at(0).dueDay == std::optional<int>(5));
    CHECK(bills.at(1).name == "Netflix");
    CHECK_FALSE(bills.at(1).dueDay.has_value());
    CHECK(bills.at(2).name == "Phone");
    CHECK(bills.at(2).dueDay == std::optional<int>(31));
    CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);
}

TEST_CASE("a file whose fixed_bills table has no due_day column loads with no due days") {
    TempDir tmp;
    makeCurrentFile(tmp);
    // The table as a build before due days made it: the same three columns, no due_day.
    REQUIRE(rawExec(
        tmp.path(),
        {QStringLiteral("DROP TABLE fixed_bills"),
         QStringLiteral("CREATE TABLE fixed_bills(position INTEGER PRIMARY KEY,"
                        " name TEXT NOT NULL CHECK(length(name) > 0),"
                        " amount_cents INTEGER NOT NULL CHECK(amount_cents >= 0))"),
         QStringLiteral("INSERT INTO income_plan(id, monthly_income_cents) VALUES(1, 120000)"),
         QStringLiteral("INSERT INTO fixed_bills VALUES(0, 'Rent', 65000)"),
         QStringLiteral("INSERT INTO fixed_bills VALUES(1, 'Phone', 4550)")}));
    REQUIRE(rawInt(tmp.path(), "PRAGMA user_version") == 4);

    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.incomePlan().has_value());
        REQUIRE(model.incomePlan()->bills.size() == 2);
        CHECK(model.incomePlan()->bills.at(0).name == "Rent");
        CHECK(model.incomePlan()->bills.at(0).amountCents == 65000);
        CHECK_FALSE(model.incomePlan()->bills.at(0).dueDay.has_value());
        CHECK_FALSE(model.incomePlan()->bills.at(1).dueDay.has_value());
        CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);  // after load

        // Saving with a due day now set works on the same file, still at version 4.
        QVector<FixedBill> bills = model.incomePlan()->bills;
        bills[0].dueDay = 5;
        IncomePlan plan = *model.incomePlan();
        plan.bills = bills;
        REQUIRE(model.setIncomePlan(plan));
        REQUIRE(store.save(model));
        CHECK(rawInt(tmp.path(), "PRAGMA user_version") == 4);  // after save
    }

    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.incomePlan().has_value());
    REQUIRE(reloaded.incomePlan()->bills.size() == 2);
    CHECK(reloaded.incomePlan()->bills.at(0).dueDay == std::optional<int>(5));
    CHECK_FALSE(reloaded.incomePlan()->bills.at(1).dueDay.has_value());
}

TEST_CASE("a saved due day outside 1 to 31 rejects the load and changes nothing") {
    for (const char *bad : {"0", "32"}) {
        CAPTURE(bad);
        TempDir tmp;
        makeCurrentFile(tmp);
        REQUIRE(rawExec(
            tmp.path(),
            {QStringLiteral("INSERT INTO income_plan(id, monthly_income_cents) VALUES(1, 120000)"),
             QStringLiteral("INSERT INTO fixed_bills(position, name, amount_cents, due_day)"
                            " VALUES(0, 'Rent', 65000, %1)")
                 .arg(QString::fromLatin1(bad))}));

        BudgetStore store(tmp.path());
        BudgetModel model;
        QString error;
        CHECK_FALSE(store.load(model, &error));
        CHECK_FALSE(error.isEmpty());
        CHECK_FALSE(model.incomePlan().has_value());
    }
}
