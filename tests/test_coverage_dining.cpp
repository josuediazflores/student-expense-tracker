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

// The recent-list row of the entry with this place.
int coverageRowOf(const BudgetController &controller, const QString &place) {
    for (const DiningEntryRow &r : controller.diningScreen(kToday).recent)
        if (r.title == place) return r.row;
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
        REQUIRE(first.controller.logDiningPurchase("12.50", QDate(2027, 2, 1), "Benson", false));
        REQUIRE(first.controller.logDiningPurchase("3.00", QDate(2027, 2, 1), "Cellar", false));
        const int row = coverageRowOf(first.controller, "Benson");
        REQUIRE(row >= 0);
        REQUIRE(first.controller.updateDiningEntry(row, "20.25", QDate(2027, 2, 2), "Benson Dining", false));
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 2);  // no duplicate row
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.diningEntries().size() == 2);
    bool foundEdited = false;
    bool foundOther = false;
    for (const DiningEntry &e : reloaded.diningEntries()) {
        if (e.place == QStringLiteral("Benson Dining")) {
            foundEdited = true;
            CHECK(e.cents == 2025);
            CHECK(e.date == QDate(2027, 2, 2));
        } else if (e.place == QStringLiteral("Cellar")) {
            foundOther = true;
            CHECK(e.cents == 300);
            CHECK(e.date == QDate(2027, 2, 1));
        }
        CHECK(e.place != QStringLiteral("Benson"));  // the old place name is gone
    }
    CHECK(foundEdited);
    CHECK(foundOther);
}

TEST_CASE("Dining: a deleted purchase stays deleted after the app restarts and the rest is untouched") {
    TempDir tmp;
    {
        CoverageDiningSession first(tmp.path());
        REQUIRE(first.controller.saveDiningQuarter(coverageWinter()));
        REQUIRE(first.controller.logDiningPurchase("12.50", QDate(2027, 2, 1), "Benson", false));
        REQUIRE(first.controller.logDiningPurchase("3.00", QDate(2027, 2, 1), "Cellar", false));
        REQUIRE(first.controller.addExpense("5.00", QDate(2027, 2, 1), "Groceries"));
        REQUIRE(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 2);

        const int row = coverageRowOf(first.controller, "Benson");
        REQUIRE(row >= 0);
        REQUIRE(first.controller.requestDeleteDiningEntry(row));
        REQUIRE(first.controller.resolveDelete(DeleteChoice::Delete));
        CHECK(first.model.diningEntries().size() == 1);
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM dining_entries") == 1);
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.diningEntries().size() == 1);
    CHECK(reloaded.diningEntries().at(0).place == QStringLiteral("Cellar"));
    CHECK(reloaded.diningEntries().at(0).cents == 300);
    REQUIRE(reloaded.diningQuarters().size() == 1);
    CHECK(reloaded.diningQuarters().at(0).name == QStringLiteral("Winter 2027"));
    REQUIRE(reloaded.expenses().size() == 1);
    CHECK(reloaded.expenses().at(0).amountCents.toString() == QStringLiteral("500"));  // $5.00 held as cents
    CHECK(reloaded.expenses().at(0).category == QStringLiteral("Groceries"));
}
