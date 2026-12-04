// Coverage for Dining points: an edited quarter, an edited entry and a deleted entry are
// written to the file, and a fresh app reading the file sees exactly those changes.
// Each case ends the first session's scope before the same file is opened again.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "DiningPoints.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>

#include <memory>

using namespace persistence_test;

namespace {
const QDate kToday(2027, 2, 2);

struct CoverageDiningSession {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    explicit CoverageDiningSession(const QString &path) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(kToday));
    }
};

DiningQuarterEntry coverageWinter() {
    DiningQuarterEntry e;
    e.plan = "Preferred";
    e.name = "Winter 2027";
    e.pointsText = "2617.00";
    e.carriedText = "40.00";
    e.setAsideText = "150.00";
    e.start = QDate(2027, 1, 4);
    e.end = QDate(2027, 3, 19);
    return e;
}

// The shown row of the expense with this name (the row updateExpense and requestDeleteExpense take).
int coverageRowOf(const BudgetController &controller, const QString &name) {
    const TransactionsScreen t = controller.transactionsScreen();
    for (const TransactionMonth &month : t.months)
        for (const TransactionRow &row : month.rows)
            if (row.name == name) return row.shownRow;
    return -1;
}
}  // namespace

TEST_CASE("Dining: an edited quarter keeps its new name, points and dates after the app restarts") {
    TempDir tmp;
    {
        CoverageDiningSession first(tmp.path());
        REQUIRE(first.controller.saveDiningQuarter(coverageWinter()));
        DiningQuarterEntry edit = coverageWinter();
        edit.editing = 0;
        edit.plan = "Basic";
        edit.name = "Winter 2027 (edited)";
        edit.pointsText = "2237.00";
        edit.carriedText = "10.00";
        edit.setAsideText = "75.00";
        edit.start = QDate(2027, 1, 5);
        edit.end = QDate(2027, 3, 20);
        REQUIRE(first.controller.saveDiningQuarter(edit));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_quarters") == 1);  // edited in place
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.diningQuarters().size() == 1);
    const DiningQuarter &q = reloaded.diningQuarters().at(0);
    CHECK(q.name == QStringLiteral("Winter 2027 (edited)"));
    CHECK(q.plan == QStringLiteral("Basic"));
    CHECK(q.startingCents == 223700);
    CHECK(q.carriedCents == 1000);
    CHECK(q.setAsideCents == 7500);
    CHECK(q.start == QDate(2027, 1, 5));
    CHECK(q.end == QDate(2027, 3, 20));
}

TEST_CASE("Dining: an edited purchase keeps its new amount, date and place after the app restarts") {
    TempDir tmp;
    {
        CoverageDiningSession first(tmp.path());
        REQUIRE(first.controller.saveDiningQuarter(coverageWinter()));
        REQUIRE(first.controller.addExpense("12.50", QDate(2027, 2, 1), "Dining points", {}, "Benson"));
        REQUIRE(first.controller.addExpense("3.00", QDate(2027, 2, 1), "Dining points", {}, "Cellar"));
        const int row = coverageRowOf(first.controller, "Benson");
        REQUIRE(row >= 0);
        REQUIRE(first.controller.updateExpense(row, "20.25", QDate(2027, 2, 2), "Dining points", {},
                                               "Benson Dining", "", false));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 2);  // no duplicate row
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 0);  // no purchase rows
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 2);
    bool foundEdited = false;
    bool foundOther = false;
    for (const Expense &e : reloaded.expenses()) {
        CHECK(e.category == QStringLiteral("Dining points"));
        CHECK(e.paidWith == ExpensePayment::DiningPoints);
        if (e.name == QStringLiteral("Benson Dining")) {
            foundEdited = true;
            CHECK(e.amountCents.toString() == QStringLiteral("2025"));
            CHECK(e.date == QDate(2027, 2, 2));
        } else if (e.name == QStringLiteral("Cellar")) {
            foundOther = true;
            CHECK(e.amountCents.toString() == QStringLiteral("300"));
            CHECK(e.date == QDate(2027, 2, 1));
        }
        CHECK(e.name != QStringLiteral("Benson"));  // the old place name is gone
    }
    CHECK(foundEdited);
    CHECK(foundOther);
    CHECK(reloaded.diningEntries().isEmpty());
}

TEST_CASE("Dining: a deleted purchase stays deleted after the app restarts and the rest is untouched") {
    TempDir tmp;
    {
        CoverageDiningSession first(tmp.path());
        REQUIRE(first.controller.saveDiningQuarter(coverageWinter()));
        REQUIRE(first.controller.addExpense("12.50", QDate(2027, 2, 1), "Dining points", {}, "Benson"));
        REQUIRE(first.controller.addExpense("3.00", QDate(2027, 2, 1), "Dining points", {}, "Cellar"));
        REQUIRE(first.controller.addExpense("5.00", QDate(2027, 2, 1), "Groceries"));
        REQUIRE(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 3);

        const int row = coverageRowOf(first.controller, "Benson");
        REQUIRE(row >= 0);
        REQUIRE(first.controller.requestDeleteExpense(row));
        REQUIRE(first.controller.resolveDelete(DeleteChoice::Delete));
        CHECK(first.model.expenses().size() == 2);
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM expenses") == 2);
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 0);  // no purchase rows
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.expenses().size() == 2);
    bool foundCellar = false;
    bool foundGroceries = false;
    for (const Expense &e : reloaded.expenses()) {
        CHECK(e.name != QStringLiteral("Benson"));
        if (e.name == QStringLiteral("Cellar")) {
            foundCellar = true;
            CHECK(e.amountCents.toString() == QStringLiteral("300"));
            CHECK(e.date == QDate(2027, 2, 1));
            CHECK(e.category == QStringLiteral("Dining points"));
            CHECK(e.paidWith == ExpensePayment::DiningPoints);
        } else if (e.category == QStringLiteral("Groceries")) {
            foundGroceries = true;
            CHECK(e.amountCents.toString() == QStringLiteral("500"));  // $5.00 held as cents
            CHECK(e.date == QDate(2027, 2, 1));
            CHECK(e.paidWith == ExpensePayment::Card);
        }
    }
    CHECK(foundCellar);
    CHECK(foundGroceries);
    CHECK(reloaded.diningEntries().isEmpty());
    REQUIRE(reloaded.diningQuarters().size() == 1);
    CHECK(reloaded.diningQuarters().at(0).name == QStringLiteral("Winter 2027"));
}
