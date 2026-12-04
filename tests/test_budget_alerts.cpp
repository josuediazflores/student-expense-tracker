// Budget and bill alerts, controller side: BudgetController::alerts(today, thresholdPercent) and
// the helpers in BudgetAlerts.h. Built from docs/plans/alerts.md "Settled decisions", "Interfaces",
// "Keys", "Texts" and "Tests". Every case passes a fixed day, Thursday 2026-12-03, except the
// month-wrap cases (Dec 30 2026 and Feb 27 2027), so nothing depends on the real calendar.
#include "doctest.h"

#include "BudgetAlerts.h"
#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "Subscriptions.h"
#include "persistence_test_support.h"

#include <QByteArray>
#include <QDate>
#include <QFile>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QVector>

#include <optional>

using namespace persistence_test;

namespace {
const QDate kToday(2026, 12, 3);  // a Thursday
const QDate kDec1(2026, 12, 1);
const QDate kDec31(2026, 12, 31);

QString S(const char *text) { return QString::fromUtf8(text); }
// " · " with the real middle dot (U+00B7), as the alert texts spell it.
const QString kDot = QString::fromUtf8(" \xC2\xB7 ");

struct World {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    World() { controller.setDisplay(&display); }

    void budget(const char *category, qint64 cents, const QDate &start = kDec1,
                const QDate &end = kDec31) {
        QString error;
        REQUIRE_MESSAGE(model.addBudget({S(category), cents, start, end}, &error), error.toStdString());
    }
    void spend(const char *amount, const char *category, const QDate &date = QDate(2026, 12, 2)) {
        QString error;
        REQUIRE_MESSAGE(model.addExpense(S(amount), date, S(category), &error), error.toStdString());
    }
    // Replaces the plan with these bills: name, cents, due day (0 means none).
    struct B {
        const char *name;
        qint64 cents;
        int dueDay;
    };
    void bills(const QVector<B> &list) {
        IncomePlan plan;
        plan.monthlyMoneyCents = 300000;
        for (const B &b : list) {
            FixedBill bill;
            bill.name = S(b.name);
            bill.amountCents = b.cents;
            if (b.dueDay > 0) bill.dueDay = b.dueDay;
            plan.bills.append(bill);
        }
        QString error;
        REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
    }
    QVector<BudgetAlert> alerts(int threshold = 80, const QDate &today = kToday) const {
        return controller.alerts(today, threshold);
    }
    // Groceries $100.00 for December with $92.00 spent: a $20.40 charge takes it over.
    void groceriesNearTheEdge() {
        budget("Groceries", 10000);
        spend("92.00", "Groceries", QDate(2026, 12, 5));
        display = FakeDisplay();
    }
};

QStringList keysOf(const QVector<BudgetAlert> &alerts) {
    QStringList keys;
    for (const BudgetAlert &a : alerts) keys.append(a.key);
    return keys;
}

// Names are the text up to the separator, so order checks read like the banner.
QStringList namesOf(const QVector<BudgetAlert> &alerts) {
    QStringList names;
    for (const BudgetAlert &a : alerts) names.append(a.text.section(kDot, 0, 0));
    return names;
}

int countOf(const QVector<BudgetAlert> &alerts, AlertKind kind) {
    int n = 0;
    for (const BudgetAlert &a : alerts) n += a.kind == kind ? 1 : 0;
    return n;
}

BudgetAlert only(const QVector<BudgetAlert> &alerts) {
    REQUIRE(alerts.size() == 1);
    return alerts.at(0);
}
}  // namespace

// ---- 1. Nearing boundary ---------------------------------------------------------------

TEST_CASE("just under the share gives no alert") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("79.99", "Dining out");
    CHECK(w.alerts(80).isEmpty());
}

TEST_CASE("exactly at the share is Nearing with the exact texts") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("80.00", "Dining out");
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::Nearing);
    CHECK(a.key == S("near|Dining out|2026-12-01|2026-12-31"));
    CHECK(a.until == kDec31);
    CHECK(a.amount == S("$20.00 left"));
    CHECK(a.text == S("Dining out") + kDot + S("80% used, past your 80% alert"));
    CHECK(a.statusText == S("Watch"));
    CHECK(a.notifyTitle == S("Dining out is at 80% of its budget"));
    CHECK(a.notifyBody == S("$20.00 left of $100.00. You set alerts at 80%."));
}

TEST_CASE("one cent under the limit is Nearing at 99 percent, never rounded up") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("99.99", "Dining out");
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::Nearing);
    CHECK(a.amount == S("$0.01 left"));
    CHECK(a.text == S("Dining out") + kDot + S("99% used, past your 80% alert"));
}

// ---- 2. Passed -------------------------------------------------------------------------

TEST_CASE("spending exactly the limit is Passed as Used up with the exact texts") {
    World w;
    w.budget("Groceries", 5000);
    w.spend("50.00", "Groceries");
    const BudgetAlert a = only(w.alerts(80));  // one alert, so no Nearing next to it
    CHECK(a.kind == AlertKind::Passed);
    CHECK(a.key == S("over|Groceries|2026-12-01|2026-12-31"));
    CHECK(a.until == kDec31);
    CHECK(a.amount == S("$0.00 left"));
    CHECK(a.text == S("Groceries") + kDot + S("all of its $50.00 budget used"));
    CHECK(a.statusText == S("Used up"));
    CHECK(a.notifyTitle == S("Groceries has used all of its budget"));
    CHECK(a.notifyBody == S("$0.00 left of its $50.00 budget."));
}

TEST_CASE("spending past the limit is Passed as Over with the exact texts") {
    World w;
    w.budget("Groceries", 5000);
    w.spend("53.15", "Groceries");
    const BudgetAlert a = only(w.alerts(80));  // and no Nearing for the same budget
    CHECK(a.kind == AlertKind::Passed);
    CHECK(a.key == S("over|Groceries|2026-12-01|2026-12-31"));
    CHECK(a.amount == S("$3.15 over"));
    CHECK(a.text == S("Groceries") + kDot + S("over its $50.00 budget"));
    CHECK(a.statusText == S("Over"));
    CHECK(a.notifyTitle == S("Groceries is over budget"));
    CHECK(a.notifyBody == S("$3.15 over its $50.00 budget."));
}

// ---- 3. Fractions of a cent ------------------------------------------------------------

TEST_CASE("a fraction of a cent under the share gives no alert, exactly 8.000 of $10.00 does") {
    World under;
    under.budget("Dining out", 1000);
    under.spend("7.999", "Dining out");
    CHECK(under.alerts(80).isEmpty());
    World exact;
    exact.budget("Dining out", 1000);
    exact.spend("8.000", "Dining out");
    CHECK(only(exact.alerts(80)).kind == AlertKind::Nearing);
}

// ---- 4. The threshold changes the result -----------------------------------------------

TEST_CASE("85 of 100 is Nearing at 80 and at 85 but not at 90") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("85.00", "Dining out");
    const BudgetAlert at80 = only(w.alerts(80));
    CHECK(at80.kind == AlertKind::Nearing);
    CHECK(at80.amount == S("$15.00 left"));
    CHECK(at80.text == S("Dining out") + kDot + S("85% used, past your 80% alert"));
    CHECK(at80.notifyTitle == S("Dining out is at 85% of its budget"));
    CHECK(at80.notifyBody == S("$15.00 left of $100.00. You set alerts at 80%."));
    const BudgetAlert at85 = only(w.alerts(85));
    CHECK(at85.kind == AlertKind::Nearing);
    CHECK(at85.text == S("Dining out") + kDot + S("85% used, past your 85% alert"));
    CHECK(at85.notifyBody == S("$15.00 left of $100.00. You set alerts at 85%."));
    CHECK(w.alerts(90).isEmpty());
}

TEST_CASE("at 100 only Passed alerts exist") {
    World w;
    w.budget("Dining out", 10000);
    w.budget("Books", 10000);
    w.budget("Fun", 10000);
    w.spend("99.99", "Dining out");
    w.spend("100.00", "Books");
    w.spend("120.00", "Fun");
    const QVector<BudgetAlert> alerts = w.alerts(100);
    CHECK(alerts.size() == 2);
    CHECK(countOf(alerts, AlertKind::Passed) == 2);
    CHECK(countOf(alerts, AlertKind::Nearing) == 0);
}

// ---- 5. validAlertPercent --------------------------------------------------------------

TEST_CASE("validAlertPercent falls back to 80 outside 50 to 100 and keeps values inside") {
    CHECK(kDefaultAlertPercent == 80);
    CHECK(kMinAlertPercent == 50);
    CHECK(kMaxAlertPercent == 100);
    CHECK(kAlertPercentStep == 5);
    for (int bad : {0, 49, 101, 120, -5}) CHECK(validAlertPercent(bad) == 80);
    for (int good : {50, 75, 100}) CHECK(validAlertPercent(good) == good);
}

TEST_CASE("alerts treats a bad threshold as 80") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("85.00", "Dining out");
    for (int bad : {0, 120, 49, -5}) {
        const BudgetAlert a = only(w.alerts(bad));
        CHECK(a.kind == AlertKind::Nearing);
        CHECK(a.text == S("Dining out") + kDot + S("85% used, past your 80% alert"));
    }
}

// ---- 6. Only budgets active today ------------------------------------------------------

TEST_CASE("an ended budget and a future budget over their limit give nothing") {
    World w;
    w.budget("Groceries", 5000, QDate(2026, 11, 1), QDate(2026, 11, 30));
    w.spend("60.00", "Groceries", QDate(2026, 11, 10));
    w.budget("Books", 5000, QDate(2026, 12, 4), kDec31);
    w.spend("60.00", "Books", QDate(2026, 12, 5));
    CHECK(w.alerts(80).isEmpty());
}

TEST_CASE("a budget that ends today and one that starts today both still alert") {
    World w;
    w.budget("Groceries", 5000, QDate(2026, 11, 1), kToday);
    w.spend("60.00", "Groceries", QDate(2026, 11, 10));
    w.budget("Books", 5000, kToday, kDec31);
    w.spend("60.00", "Books", kToday);
    const QVector<BudgetAlert> alerts = w.alerts(80);
    CHECK(countOf(alerts, AlertKind::Passed) == 2);
    CHECK(keysOf(alerts).contains(S("over|Groceries|2026-11-01|2026-12-03")));
    CHECK(keysOf(alerts).contains(S("over|Books|2026-12-03|2026-12-31")));
}

// ---- 7. A $0 budget --------------------------------------------------------------------

TEST_CASE("a $0 budget gives nothing until $1 is spent, then it is Passed") {
    World w;
    CHECK(w.alerts(80).isEmpty());  // no budgets, no income plan, no bills
    w.budget("Gifts", 0);
    CHECK(w.alerts(80).isEmpty());
    w.spend("1.00", "Gifts");
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::Passed);
    CHECK(a.amount == S("$1.00 over"));
}

// ---- 8. Bills --------------------------------------------------------------------------

TEST_CASE("a bill due today alerts with the today texts") {
    World w;
    w.bills({{"Rent", 65000, 3}});
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::BillDue);
    CHECK(a.key == S("bill|Rent|65000|2026-12-03"));
    CHECK(a.until == kToday);
    CHECK(a.amount == S("$650.00"));
    CHECK(a.text == S("Rent") + kDot + S("due today"));
    CHECK(a.statusText == S("Bill due"));
    CHECK(a.notifyTitle == S("Rent is due today"));
    CHECK(a.notifyBody == S("$650.00, due Thu, Dec 3."));
}

TEST_CASE("a bill due tomorrow alerts with the tomorrow texts") {
    World w;
    w.bills({{"Rent", 65000, 4}});
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.text == S("Rent") + kDot + S("due tomorrow"));
    CHECK(a.notifyTitle == S("Rent is due tomorrow"));
    CHECK(a.notifyBody == S("$650.00, due Fri, Dec 4."));
}

TEST_CASE("a bill due the day after tomorrow alerts with the dated texts") {
    World w;
    w.bills({{"Rent", 65000, 5}});
    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.until == QDate(2026, 12, 5));
    CHECK(a.text == S("Rent") + kDot + S("due Sat, Dec 5"));
    CHECK(a.notifyTitle == S("Rent is due Sat, Dec 5"));
    CHECK(a.notifyBody == S("$650.00, due Sat, Dec 5."));
}

TEST_CASE("a bill 3 days ahead, one already past, and one with no due day do not alert") {
    World w;
    w.bills({{"Phone", 4500, 6}, {"Gym", 2000, 2}, {"Netflix", 1549, 0}});
    CHECK(w.alerts(80).isEmpty());
}

// ---- 9. Bill month wrap ----------------------------------------------------------------

TEST_CASE("on Dec 30 a bill due on the 1st alerts for Jan 1") {
    World w;
    w.bills({{"Rent", 65000, 1}});
    const BudgetAlert a = only(w.alerts(80, QDate(2026, 12, 30)));
    CHECK(a.until == QDate(2027, 1, 1));
    CHECK(a.key == S("bill|Rent|65000|2027-01-01"));
    CHECK(a.text == S("Rent") + kDot + S("due Fri, Jan 1"));
}

TEST_CASE("on Feb 27 2027 a bill due on the 31st alerts as due tomorrow, Feb 28") {
    World w;
    w.bills({{"Rent", 65000, 31}});
    const BudgetAlert a = only(w.alerts(80, QDate(2027, 2, 27)));
    CHECK(a.until == QDate(2027, 2, 28));
    CHECK(a.text == S("Rent") + kDot + S("due tomorrow"));
}

// ---- 10. Order -------------------------------------------------------------------------

TEST_CASE("alerts run Passed, then BillDue, then Nearing, each in its own order") {
    World w;
    for (const char *name : {"Alpha", "Books", "Fun", "Zed", "Dining", "Coffee", "Snacks"})
        w.budget(name, 10000);
    w.spend("110.00", "Alpha");
    w.spend("110.00", "Books");
    w.spend("130.00", "Fun");
    w.spend("100.00", "Zed");
    w.spend("95.00", "Dining");
    w.spend("85.00", "Coffee");
    w.spend("85.00", "Snacks");
    w.bills({{"Phone", 4500, 5}, {"Rent", 65000, 3}, {"Gym", 2000, 4}, {"Internet", 6000, 3}});

    const QVector<BudgetAlert> alerts = w.alerts(80);
    // Most over first, ties A-Z (Alpha before Books); exactly used is least over.
    // Bills soonest first, ties A-Z; Nearing highest share first, ties A-Z.
    CHECK(namesOf(alerts) == QStringList({"Fun", "Alpha", "Books", "Zed", "Internet", "Rent", "Gym",
                                          "Phone", "Dining", "Coffee", "Snacks"}));
    CHECK(countOf(alerts, AlertKind::Passed) == 4);
    CHECK(countOf(alerts, AlertKind::BillDue) == 4);
    CHECK(countOf(alerts, AlertKind::Nearing) == 3);
}

// ---- 11. Keys --------------------------------------------------------------------------

TEST_CASE("an alert's key is the same on every call and at any threshold") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("90.00", "Dining out");
    w.bills({{"Rent", 65000, 3}});
    const QStringList first = keysOf(w.alerts(80));
    CHECK(first.size() == 2);
    CHECK(keysOf(w.alerts(80)) == first);
    CHECK(keysOf(w.alerts(85)) == first);
}

TEST_CASE("the next month's budget and bill get different keys") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("90.00", "Dining out");
    w.budget("Dining out", 10000, QDate(2027, 1, 1), QDate(2027, 1, 31));
    w.spend("90.00", "Dining out", QDate(2027, 1, 2));
    w.bills({{"Rent", 65000, 3}});
    const QStringList december = keysOf(w.alerts(80, kToday));
    const QStringList january = keysOf(w.alerts(80, QDate(2027, 1, 3)));
    REQUIRE(december.size() == 2);
    REQUIRE(january.size() == 2);
    for (const QString &key : december) CHECK_FALSE(january.contains(key));
}

TEST_CASE("one budget has a different key as Nearing than as Passed") {
    World w;
    w.budget("Dining out", 10000);
    w.spend("85.00", "Dining out");
    const BudgetAlert near = only(w.alerts(80));
    w.spend("20.00", "Dining out");
    const BudgetAlert over = only(w.alerts(80));
    CHECK(near.kind == AlertKind::Nearing);
    CHECK(over.kind == AlertKind::Passed);
    CHECK(near.key != over.key);
}

// ---- 12. Memory ------------------------------------------------------------------------

TEST_CASE("alertMemoryEntry is the until date, one space, then the key") {
    BudgetAlert a;
    a.key = S("near|Dining out|2026-12-01|2026-12-31");
    a.until = kDec31;
    CHECK(alertMemoryEntry(a) == S("2026-12-31 near|Dining out|2026-12-01|2026-12-31"));
}

TEST_CASE("forgetEndedAlerts keeps today and later, drops earlier and malformed entries") {
    const QStringList entries = {S("2026-12-02 over|A"), S("2026-12-03 over|B"), S("garbage"),
                                 S("2026-12-04 bill|C"), S("2026-13-45 over|D"), S(""),
                                 S("2027-01-01 near|E")};
    const QStringList kept = forgetEndedAlerts(entries, kToday);
    const QStringList expected = {S("2026-12-03 over|B"), S("2026-12-04 bill|C"),
                                  S("2027-01-01 near|E")};
    CHECK(kept == expected);
    CHECK(forgetEndedAlerts({}, kToday).isEmpty());
}

TEST_CASE("alertsNotIn removes alerts whose entry is listed and keeps the order") {
    const auto make = [](const char *key, const QDate &until) {
        BudgetAlert a;
        a.key = S(key);
        a.until = until;
        return a;
    };
    const QVector<BudgetAlert> alerts = {make("over|A", kDec31), make("bill|B", kToday),
                                         make("near|C", kDec31)};
    const QStringList entries = {alertMemoryEntry(alerts.at(1)), S("2026-12-31 over|other")};
    CHECK(keysOf(alertsNotIn(alerts, entries)) == QStringList({S("over|A"), S("near|C")}));
    CHECK(keysOf(alertsNotIn(alerts, {})) == keysOf(alerts));
    // The same key with another end date is another period, so it does not hide the alert.
    CHECK(alertsNotIn(alerts, {S("2026-12-30 over|A")}).size() == 3);
}

// ---- 13. Without a question ------------------------------------------------------------

TEST_CASE("CSV import past a limit alerts without a question") {
    World w;
    w.groceriesNearTheEdge();
    CHECK(only(w.alerts(80)).kind == AlertKind::Nearing);

    QTemporaryDir dir;
    QFile file(dir.filePath(S("safeway.csv")));
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
               "12/05/2026,12/05/2026,SAFEWAY #44,Shopping,Sale,-20.40,\n");
    file.close();

    const ImportPreview preview = w.controller.previewCsvImport(file.fileName());
    REQUIRE(preview.rows.size() == 1);
    REQUIRE(preview.rows[0].category == S("Groceries"));
    const ImportResult result = w.controller.importCsvRows(preview, kToday);
    CHECK(result.added == 1);
    CHECK(w.display.decisions.empty());
    CHECK(w.display.conflicts.empty());
    CHECK(w.display.deletions.empty());

    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::Passed);
    CHECK(a.amount == S("$12.40 over"));
}

TEST_CASE("Subscription charge past a limit alerts without a question") {
    World w;
    w.groceriesNearTheEdge();
    Subscription meals;
    meals.name = S("Meal kit");
    meals.amountCents = 2040;
    meals.category = S("Groceries");
    meals.billingDay = 3;
    meals.lastChargedMonth = QDate(2026, 11, 1);
    QString error;
    REQUIRE_MESSAGE(w.model.addSubscription(meals, &error), error.toStdString());
    CHECK(only(w.alerts(80)).kind == AlertKind::Nearing);

    CHECK(w.controller.postDueSubscriptions(kToday) == 1);
    CHECK(w.display.decisions.empty());
    CHECK(w.display.conflicts.empty());

    const BudgetAlert a = only(w.alerts(80));
    CHECK(a.kind == AlertKind::Passed);
    CHECK(a.amount == S("$12.40 over"));
}

// ---- 14. The existing over-budget question ---------------------------------------------

TEST_CASE("adding an expense that takes a category over still asks the existing question") {
    World w;
    w.groceriesNearTheEdge();
    CHECK_FALSE(w.controller.addExpense(S("20.40"), QDate(2026, 12, 5), S("Groceries")));
    CHECK(w.display.decisions.size() == 1);
}
