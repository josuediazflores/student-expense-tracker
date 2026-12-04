// Plaid sandbox transactions mapped into the CSV import pipeline: which transactions become
// spending rows, the merchant/name choice, dates, exact cents, pending and duplicate handling,
// the "Bank import" tag and Undo. Built from docs/plans/plaid-import.md "Interfaces" and
// "Review Focus" 2-4; no network, transactions are built as JSON in the test.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "PlaidImport.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

using namespace persistence_test;

namespace {
const QDate kDec3(2026, 12, 3);
const QDate kNov28(2026, 11, 28);

QString S(const char *text) { return QString::fromUtf8(text); }

// One Plaid transaction. A null `merchant` writes merchant_name: null.
QJsonObject txn(const char *id, const char *date, const char *name, const char *merchant,
                double amount, bool pending = false) {
    QJsonObject o;
    o["transaction_id"] = S(id);
    o["date"] = S(date);
    o["name"] = S(name);
    o["merchant_name"] = merchant ? QJsonValue(S(merchant)) : QJsonValue(QJsonValue::Null);
    o["amount"] = amount;
    o["pending"] = pending;
    return o;
}

struct Wired {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    Wired() { controller.setDisplay(&display); }
    void addExisting(const char *amount, const QDate &date, const char *name) {
        QString error;
        REQUIRE_MESSAGE(model.addExpense(S(amount), date, S("Other"), {}, S(name), QString(), &error),
                        error.toStdString());
    }
    const Expense *find(const char *name) const {
        for (const Expense &e : model.expenses())
            if (e.name == S(name)) return &e;
        return nullptr;
    }
};
}  // namespace

TEST_CASE("Plaid mapping: a positive amount is kept as a spending row") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "Cafe", "Corner Cafe", 4.33)});
    CHECK(p.error.isEmpty());
    CHECK_FALSE(p.needsColumns);
    CHECK(p.rowsFound == 1);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Corner Cafe"));
    CHECK(p.rows[0].amountText == S("4.33"));
    CHECK(p.notSpending == 0);
    CHECK(p.badRows == 0);
}

TEST_CASE("Plaid mapping: negative amounts (income, refunds) are skipped and counted as not spending") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "Payroll", nullptr, -500.0), txn("t2", "2026-11-27", "Cafe", "Corner Cafe", 4.33),
                   txn("t3", "2026-11-26", "Refund", "Bookstore", -12.0)});
    CHECK(p.rowsFound == 3);
    CHECK(p.notSpending == 2);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Corner Cafe"));
}

TEST_CASE("Plaid mapping: a refund of a saved purchase is skipped, not subtracted") {
    Wired w;
    w.addExisting("30.00", kNov28, "BOOKSTORE");
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "BOOKSTORE", "BOOKSTORE", -30.0)});
    CHECK(p.rows.isEmpty());
    CHECK(p.notSpending == 1);
    CHECK(p.duplicates == 0);
    w.controller.importCsvRows(p, kDec3);
    REQUIRE(w.model.expenses().size() == 1);
    CHECK(w.model.expenses()[0].amountCents == DecimalCents(3000));
}

TEST_CASE("Plaid mapping: merchant_name is used as the name when present") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "STARBUCKS STORE 123", "Starbucks", 6.5)});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Starbucks"));
}

TEST_CASE("Plaid mapping: a null merchant_name falls back to name") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "UNITED AIRLINES", nullptr, 89.4)});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("UNITED AIRLINES"));
}

TEST_CASE("Plaid mapping: a missing merchant_name falls back to name") {
    Wired w;
    QJsonObject o = txn("t1", "2026-11-28", "UBER 063015", nullptr, 18.0);
    o.remove("merchant_name");
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{o});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("UBER 063015"));
}

TEST_CASE("Plaid mapping: a name with a comma and quotes comes through whole") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "SMITH, J \"THE BAR\", NYC", nullptr, 20.0)});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("SMITH, J \"THE BAR\", NYC"));
    CHECK(p.badRows == 0);
}

TEST_CASE("Plaid mapping: an ISO date becomes that date") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "Cafe", "Corner Cafe", 4.33)});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].date == kNov28);
}

TEST_CASE("Plaid mapping: cents are exact") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "A", nullptr, 4.33), txn("t2", "2026-11-28", "B", nullptr, 1234.5),
                   txn("t3", "2026-11-28", "C", nullptr, 0.1), txn("t4", "2026-11-28", "D", nullptr, 12.0)});
    REQUIRE(p.rows.size() == 4);
    CHECK(p.rows[0].amountText == S("4.33"));
    CHECK(p.rows[1].amountText == S("1234.50"));
    CHECK(p.rows[2].amountText == S("0.10"));
    CHECK(p.rows[3].amountText == S("12.00"));
}

TEST_CASE("Plaid mapping: a sum of several amounts stays exact") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "A", nullptr, 0.1), txn("t2", "2026-11-28", "B", nullptr, 0.2),
                   txn("t3", "2026-11-28", "C", nullptr, 4.33)});
    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.added == 3);
    REQUIRE(w.model.expenses().size() == 3);
    DecimalCents sum(0);
    for (const Expense &e : w.model.expenses()) sum = sum + e.amountCents;
    CHECK(sum == DecimalCents(463));
}

TEST_CASE("Plaid mapping: pending transactions are left out") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "Posted", nullptr, 5.0), txn("t2", "2026-11-28", "Pending", nullptr, 7.0, true)});
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Posted"));
    CHECK(p.badRows == 0);
    CHECK(p.notSpending == 0);
}

TEST_CASE("Plaid mapping: a transaction matching a saved expense counts as a duplicate") {
    Wired w;
    w.addExisting("30.00", kNov28, "BOOKSTORE");
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "BOOKSTORE", "BOOKSTORE", 30.0), txn("t2", "2026-11-27", "GYM", "GYM", 20.0)});
    CHECK(p.duplicates == 1);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("GYM"));
}

TEST_CASE("Plaid mapping: the preview names the format and the Bank import tag prefix") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(QJsonArray{txn("t1", "2026-11-28", "Cafe", nullptr, 4.33)});
    CHECK(p.formatName == S("Plaid sandbox"));
    CHECK(p.tagPrefix == S("Bank import "));
    CHECK(p.path.isEmpty());
    CHECK(p.fileName == S("your bank"));
}

TEST_CASE("Plaid mapping: a plain preview keeps the Import tag prefix") {
    const ImportPreview p;
    CHECK(p.tagPrefix == S("Import "));
}

TEST_CASE("Plaid mapping: importing tags the expenses Bank import Dec 3 and Undo removes them") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "Cafe", "Corner Cafe", 4.33), txn("t2", "2026-11-27", "GYM", nullptr, 20.0)});
    const ImportResult r = w.controller.importCsvRows(p, kDec3);
    CHECK(r.added == 2);
    CHECK(r.tag == S("Bank import Dec 3"));
    CHECK(r.canUndo);
    REQUIRE(w.model.expenses().size() == 2);
    for (const Expense &e : w.model.expenses()) CHECK(e.tags == QStringList{S("Bank import Dec 3")});
    const Expense *cafe = w.find("Corner Cafe");
    REQUIRE(cafe != nullptr);
    CHECK(cafe->date == kNov28);
    CHECK(cafe->amountCents == DecimalCents(433));

    CHECK(w.controller.undoLastImport());
    CHECK(w.model.expenses().isEmpty());
}

TEST_CASE("Plaid mapping: a zero amount is a bad row") {
    Wired w;
    const ImportPreview p = w.controller.previewBankImport(
        QJsonArray{txn("t1", "2026-11-28", "Free sample", nullptr, 0.0), txn("t2", "2026-11-28", "Cafe", nullptr, 4.0)});
    CHECK(p.badRows == 1);
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].name == S("Cafe"));
}

TEST_CASE("Plaid mapping: tableFromTransactions gives date, name, amount, merchant records in order") {
    const CsvImport::Table t = PlaidImport::tableFromTransactions(
        QJsonArray{txn("t1", "2026-11-28", "STARBUCKS 123", "Starbucks", 4.33), txn("t2", "2026-11-27", "Payroll", nullptr, -500.0),
                   txn("t3", "2026-11-26", "Pending one", nullptr, 3.0, true)});
    CHECK(t.error.isEmpty());
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[0] == QStringList{S("2026-11-28"), S("STARBUCKS 123"), S("4.33"), S("Starbucks")});
    CHECK(t.records[1] == QStringList{S("2026-11-27"), S("Payroll"), S("-500.00"), S("")});
    REQUIRE(t.lines.size() == 2);
    CHECK(t.lines[0] == 1);
    CHECK(t.lines[1] == 2);
}

TEST_CASE("Plaid mapping: layout reads the four columns with no header and spending positive") {
    const CsvImport::Layout l = PlaidImport::layout();
    CHECK(l.headerRecord == -1);
    CHECK(l.date == 0);
    CHECK(l.name == 1);
    CHECK(l.amount == 2);
    CHECK(l.merchant == 3);
    CHECK(l.sign == CsvImport::Sign::SpendingPositive);
    CHECK(l.formatName == S("Plaid sandbox"));
    CHECK(QString::fromLatin1(PlaidImport::formatName) == S("Plaid sandbox"));
}
