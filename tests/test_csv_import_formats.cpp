// One test case per bank format in docs/plans/csv-import.md "Formats". Each fixture uses the
// documented header text verbatim (from team-researcher, 2026-12-03) and runs the whole read:
// readTable, detectLayout, readRows. A purchase is Spending with a POSITIVE amount; a payment,
// refund or credit is NotSpending. These cases also guard the spending sign of every format,
// so each one asserts a purchase and a payment of the opposite sign.
#include "doctest.h"

#include "CsvImport.h"

#include <QByteArray>
#include <QDate>
#include <QString>
#include <QStringList>

using namespace CsvImport;

namespace {
QString S(const char *text) { return QString::fromUtf8(text); }

struct Parsed {
    Table table;
    Layout layout;
    QVector<Row> rows;
};

Parsed run(const QByteArray &csv) {
    Parsed p;
    p.table = readTable(csv);
    REQUIRE(p.table.error.isEmpty());
    p.layout = detectLayout(p.table);
    p.rows = readRows(p.table, p.layout);
    return p;
}

void checkSpending(const Row &row, const QDate &date, const char *name, int cents) {
    CHECK(row.kind == RowKind::Spending);
    CHECK(row.date == date);
    CHECK(row.name == S(name));
    CHECK_FALSE(row.amount.isNegative());
    CHECK(row.amount == cents);
}
}  // namespace

TEST_CASE("knownFormatNames lists the ten formats in the plan's order") {
    const QStringList expected = {S("Chase card"),
                                  S("Chase checking"),
                                  S("Bank of America checking"),
                                  S("Bank of America card"),
                                  S("Wells Fargo"),
                                  S("Capital One"),
                                  S("Discover"),
                                  S("Apple Card"),
                                  S("American Express"),
                                  S("SCU Student Budget")};
    CHECK(knownFormatNames() == expected);
}

TEST_CASE("Chase card: a negative Sale is spending, a Payment and a Return are not") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        "01/05/2025,01/06/2025,STARBUCKS STORE 123,Food & Drink,Sale,-20.54,\n"
        "01/10/2025,01/10/2025,Payment Thank You-Mobile,,Payment,4000.00,\n"
        "01/12/2025,01/12/2025,AMAZON RETURN,Shopping,Return,413.54,\n");
    CHECK(p.layout.formatName == S("Chase card"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 3);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "STARBUCKS STORE 123", 2054);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
    CHECK(p.rows[2].kind == RowKind::NotSpending);
}

TEST_CASE("Chase card: the older file with a leading Card column reads the same") {
    const Parsed p = run(
        "Card,Transaction Date,Post Date,Description,Category,Type,Amount\n"
        "1234,01/05/2025,01/06/2025,STARBUCKS STORE 123,Food & Drink,Sale,-20.54\n"
        "1234,01/10/2025,01/10/2025,Payment Thank You-Mobile,,Payment,4000.00\n");
    CHECK(p.layout.formatName == S("Chase card"));
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "STARBUCKS STORE 123", 2054);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Chase card: a Return of a negative amount is still not spending (Type decides)") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        "01/12/2025,01/12/2025,ODD ROW,Shopping,Return,-5.00,\n");
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].kind == RowKind::NotSpending);
}

TEST_CASE("Chase checking: a negative debit is spending, a deposit is not") {
    const Parsed p = run(
        "Details,Posting Date,Description,Amount,Type,Balance,Check or Slip #\n"
        "DEBIT,01/05/2025,\"Spotify\",-10.00,DEBIT_CARD,1000.00,,\n"
        "CREDIT,01/15/2025,\"PAYROLL ACME\",2500.00,ACH_CREDIT, ,,\n");
    CHECK(p.layout.formatName == S("Chase checking"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "Spotify", 1000);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Chase checking trailing comma: rows with one more field than the header still read") {
    const Parsed p = run(
        "Details,Posting Date,Description,Amount,Type,Balance,Check or Slip #\n"
        "DEBIT,01/05/2025,\"Spotify\",-10.00,DEBIT_CARD,1000.00,,\n"
        "DEBIT,01/06/2025,\"Netflix\",-15.49,DEBIT_CARD,984.51,,\n");
    REQUIRE(p.table.records.size() == 3);
    CHECK(p.table.records[1].size() == p.table.records[0].size() + 1);
    CHECK(p.layout.formatName == S("Chase checking"));
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "Spotify", 1000);
    checkSpending(p.rows[1], QDate(2025, 1, 6), "Netflix", 1549);
}

TEST_CASE("Chase checking: a CREDIT row with a negative amount is spending (trust the sign)") {
    const Parsed p = run(
        "Details,Posting Date,Description,Amount,Type,Balance,Check or Slip #\n"
        "CREDIT,01/20/2025,\"REVERSED DEPOSIT\",-5.00,ACH_CREDIT,1000.00,,\n"
        "DEBIT,01/21/2025,\"ODD POSITIVE DEBIT\",5.00,DEBIT_CARD,1005.00,,\n");
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 20), "REVERSED DEPOSIT", 500);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Bank of America checking skips summary lines and a Beginning balance row") {
    const Parsed p = run(
        "Description,,Summary Amt.\n"
        "Beginning balance as of 01/01/2025,,\"1,234.56\"\n"
        "Total credits,,\"2,000.00\"\n"
        "Total debits,,\"-500.00\"\n"
        "Ending balance as of 01/31/2025,,\"2,734.56\"\n"
        "\n"
        "Date,Description,Amount,Running Bal.\n"
        "01/01/2025,Beginning balance as of 01/01/2025,,\"1,234.56\"\n"
        "01/03/2025,\"TRADER JOE'S #123\",-45.67,\"1,188.89\"\n"
        "01/15/2025,\"PAYROLL DEPOSIT\",2000.00,\"3,188.89\"\n");
    CHECK(p.layout.formatName == S("Bank of America checking"));
    CHECK(p.layout.complete());
    CHECK(p.layout.headerRecord == 5);
    // Only the lines after the header are rows, and the summary lines are not among them.
    REQUIRE(p.rows.size() == 3);
    CHECK(p.rows[0].kind == RowKind::Bad);
    CHECK_FALSE(p.rows[0].reason.isEmpty());
    CHECK(p.rows[0].line == 8);
    checkSpending(p.rows[1], QDate(2025, 1, 3), "TRADER JOE'S #123", 4567);
    CHECK(p.rows[1].line == 9);
    CHECK(p.rows[2].kind == RowKind::NotSpending);
}

TEST_CASE("Bank of America card: a negative purchase is spending and the Payee is its name") {
    const Parsed p = run(
        "Posted Date,Reference Number,Payee,Address,Amount\n"
        "01/05/2025,24692165DB5K0CS8M,\"STARBUCKS #123\",\"SAN JOSE CA\",-12.34\n"
        "01/10/2025,24692165DB5K0CS8N,\"ONLINE PAYMENT THANK YOU\",\"\",500.00\n");
    CHECK(p.layout.formatName == S("Bank of America card"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "STARBUCKS #123", 1234);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Wells Fargo: a file with no header, negative is spending, positive is a deposit") {
    const Parsed p = run(
        "\"01/05/2025\",\"-12.34\",\"*\",\"\",\"CHECK CARD PURCHASE STARBUCKS\"\n"
        "\"01/07/2025\",\"1500.00\",\"*\",\"\",\"DEPOSIT PAYROLL ACME\"\n"
        "\"01/09/2025\",\"-250.00\",\"*\",\"1042\",\"CHECK # 1042\"\n");
    CHECK(p.layout.formatName == S("Wells Fargo"));
    CHECK(p.layout.headerRecord == -1);
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 3);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "CHECK CARD PURCHASE STARBUCKS", 1234);
    CHECK(p.rows[0].line == 1);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
    checkSpending(p.rows[2], QDate(2025, 1, 9), "CHECK # 1042", 25000);
}

TEST_CASE("Capital One: Debit filled is spending, Credit filled is not") {
    const Parsed p = run(
        "Transaction Date,Posted Date,Card No.,Description,Category,Debit,Credit\n"
        "2025-01-05,2025-01-06,1234,Starbucks,Dining,5.25,\n"
        "2025-01-10,2025-01-11,1234,PAYMENT RECEIVED,Payment/Credit,,300.00\n");
    CHECK(p.layout.formatName == S("Capital One"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "Starbucks", 525);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Capital One: a row with neither Debit nor Credit filled is a bad row") {
    const Parsed p = run(
        "Transaction Date,Posted Date,Card No.,Description,Category,Debit,Credit\n"
        "2025-01-05,2025-01-06,1234,Starbucks,Dining,,\n");
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].kind == RowKind::Bad);
}

TEST_CASE("Discover: a positive amount is spending, a negative payment or credit is not") {
    const Parsed p = run(
        "Trans. Date,Post Date,Description,Amount,Category\n"
        "01/07/2025,01/07/2025,\"LABYRINTH BOOKS\",117.80,\"Merchandise\"\n"
        "01/09/2025,01/09/2025,\"INTERNET PAYMENT - THANK YOU\",-1502.74,\"Payments and Credits\"\n");
    CHECK(p.layout.formatName == S("Discover"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 7), "LABYRINTH BOOKS", 11780);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Apple Card: the Merchant is the name, Payment and Credit rows are not spending") {
    const Parsed p = run(
        "Transaction Date,Clearing Date,Description,Merchant,Category,Type,Amount (USD),Purchased By\n"
        "01/05/2025,01/06/2025,\"STARBUCKS 800-782-7282 CUPERTINO CA US\",Starbucks,Restaurants,Purchase,5.25,Huy\n"
        "01/10/2025,01/10/2025,\"ACH DEPOSIT INTERNET TRANSFER\",Apple Card,Payment,Payment,-100.00,Huy\n"
        "01/12/2025,01/12/2025,\"TARGET RETURN\",Target,Shopping,Credit,-20.00,Huy\n");
    CHECK(p.layout.formatName == S("Apple Card"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 3);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "Starbucks", 525);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
    CHECK(p.rows[2].kind == RowKind::NotSpending);
}

TEST_CASE("Apple Card: the 7-column file without Purchased By reads the same") {
    const Parsed p = run(
        "Transaction Date,Clearing Date,Description,Merchant,Category,Type,Amount (USD)\n"
        "01/05/2025,01/06/2025,\"STARBUCKS 800-782-7282 CUPERTINO CA US\",Starbucks,Restaurants,Purchase,5.25\n"
        "01/10/2025,01/10/2025,\"ACH DEPOSIT INTERNET TRANSFER\",Apple Card,Payment,Payment,-100.00\n");
    CHECK(p.layout.formatName == S("Apple Card"));
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "Starbucks", 525);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("Apple Card: an empty Merchant falls back to the Description") {
    const Parsed p = run(
        "Transaction Date,Clearing Date,Description,Merchant,Category,Type,Amount (USD)\n"
        "01/05/2025,01/06/2025,\"MYSTERY SHOP SAN JOSE\",,Other,Purchase,8.00\n");
    REQUIRE(p.rows.size() == 1);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "MYSTERY SHOP SAN JOSE", 800);
}

TEST_CASE("American Express: a positive charge is spending, a negative autopay is not") {
    const Parsed p = run(
        "Date,Description,Amount,Extended Details,Appears On Your Statement As,Address,City/State,Zip Code,Country,Reference,Category\n"
        "01/05/2025,\"STARBUCKS STORE 123\",5.25,\"Details\",\"STARBUCKS\",\"1 MAIN ST\",\"SAN JOSE CA\",95050,UNITED STATES,'320250050000000001',Restaurant-Restaurant\n"
        "01/10/2025,\"AUTOPAY PAYMENT - THANK YOU\",-500.00,\"\",\"\",\"\",\"\",,,'320250100000000002',\n");
    CHECK(p.layout.formatName == S("American Express"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "STARBUCKS STORE 123", 525);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}

TEST_CASE("American Express: a bare Date, Description, Amount header is ambiguous") {
    const Parsed p = run(
        "Date,Description,Amount\n"
        "01/05/2025,Coffee,5.25\n"
        "01/06/2025,Refund,-3.00\n");
    CHECK(p.layout.formatName.isEmpty());
    CHECK(p.layout.sign == Sign::Unknown);
    CHECK_FALSE(p.layout.complete());
    // The columns are guessed so the mapping step can pre-fill them.
    CHECK(p.layout.date == 0);
    CHECK(p.layout.name == 1);
    CHECK(p.layout.amount == 2);
}

TEST_CASE("SCU Student Budget: Expense rows are spending, Budget rows are not, category is kept") {
    const Parsed p = run(
        "Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\n"
        "Budget,Groceries,200.00,,2025-01-01,2025-01-31,\n"
        "Expense,Groceries,12.50,2025-01-05,,,\n");
    CHECK(p.layout.formatName == S("SCU Student Budget"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].kind == RowKind::NotSpending);
    checkSpending(p.rows[1], QDate(2025, 1, 5), "", 1250);
    CHECK(p.rows[1].category == S("Groceries"));
}

TEST_CASE("an unknown header gives no format name and an incomplete layout with the header row set") {
    const Parsed p = run(
        "When,Who,How much\n"
        "01/05/2025,Coffee,5.25\n");
    CHECK(p.layout.formatName.isEmpty());
    CHECK_FALSE(p.layout.complete());
    CHECK(p.layout.headerRecord == 0);
}

TEST_CASE("a row with a 1,001-character field is Bad, and 1,000 characters is fine") {
    const QByteArray header = "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n";
    const Parsed tooLong = run(header + "01/05/2025,01/06/2025," + QByteArray(1001, 'x') +
                               ",Shopping,Sale,-5.00,\n");
    REQUIRE(tooLong.rows.size() == 1);
    CHECK(tooLong.rows[0].kind == RowKind::Bad);
    CHECK_FALSE(tooLong.rows[0].reason.isEmpty());

    const Parsed longest = run(header + "01/05/2025,01/06/2025," + QByteArray(1000, 'x') +
                               ",Shopping,Sale,-5.00,\n");
    REQUIRE(longest.rows.size() == 1);
    CHECK(longest.rows[0].kind == RowKind::Spending);
}

TEST_CASE("names are trimmed, inner spaces collapsed and cut to 60 characters") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        "01/05/2025,01/06/2025,\"  TRADER   JOE'S    #123  \",Food,Sale,-5.00,\n"
        "01/06/2025,01/07/2025," + QByteArray(70, 'a') + ",Food,Sale,-5.00,\n");
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].name == S("TRADER JOE'S #123"));
    CHECK(p.rows[1].name == QString(60, QLatin1Char('a')));
}

TEST_CASE("bad rows say why: no date, no amount, a zero amount, an unreadable date") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        ",01/06/2025,NO DATE ROW,Food,Sale,-5.00,\n"
        "01/05/2025,01/06/2025,NO AMOUNT ROW,Food,Sale,,\n"
        "01/05/2025,01/06/2025,ZERO ROW,Food,Sale,0.00,\n"
        "13/45/2025,01/06/2025,BAD DATE ROW,Food,Sale,-5.00,\n"
        "01/05/2025,01/06/2025,OK ROW,Food,Sale,-5.00,\n");
    REQUIRE(p.rows.size() == 5);
    for (int i = 0; i < 4; ++i) CHECK(p.rows[i].kind == RowKind::Bad);
    CHECK(p.rows[4].kind == RowKind::Spending);
    CHECK(p.rows[0].reason.contains(S("no date"), Qt::CaseInsensitive));
    CHECK(p.rows[1].reason.contains(S("no amount"), Qt::CaseInsensitive));
    CHECK(p.rows[2].reason.contains(S("$0.00")));
    CHECK_FALSE(p.rows[3].reason.isEmpty());
    CHECK(p.rows[0].line == 2);
    CHECK(p.rows[3].line == 5);
}

TEST_CASE("headers match by name, trimmed and ignoring case") {
    const Parsed p = run(
        " trans. date ,POST DATE,description, Amount ,CATEGORY\n"
        "01/07/2025,01/07/2025,\"LABYRINTH BOOKS\",117.80,\"Merchandise\"\n");
    CHECK(p.layout.formatName == S("Discover"));
    REQUIRE(p.rows.size() == 1);
    checkSpending(p.rows[0], QDate(2025, 1, 7), "LABYRINTH BOOKS", 11780);
}

// ---- Round 2: review findings ---------------------------------------------------------

TEST_CASE("a row with a 20-digit amount is Bad because it is too large") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        "01/05/2025,01/06/2025,HUGE ROW,Food,Sale,-12345678901234567890.00,\n"
        "01/06/2025,01/07/2025,OK ROW,Food,Sale,-5.00,\n");
    REQUIRE(p.rows.size() == 2);
    CHECK(p.rows[0].kind == RowKind::Bad);
    CHECK(p.rows[0].reason.contains(S("too large"), Qt::CaseInsensitive));
    CHECK(p.rows[1].kind == RowKind::Spending);
}

TEST_CASE("SCU Student Budget: an amount with a fraction of a cent is spending with that exact amount") {
    const Parsed p = run(
        "Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\n"
        "Expense,Groceries,12.345,2025-01-05,,,\n");
    CHECK(p.layout.formatName == S("SCU Student Budget"));
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].kind == RowKind::Spending);
    const std::optional<DecimalCents> expected = DecimalCents::fromDollars(S("12.345"));
    REQUIRE(expected.has_value());
    CHECK(p.rows[0].amount == *expected);
}

TEST_CASE("bank formats still reject an amount with three decimals") {
    const Parsed p = run(
        "Transaction Date,Post Date,Description,Category,Type,Amount,Memo\n"
        "01/05/2025,01/06/2025,THREE DECIMALS,Food,Sale,-12.345,\n");
    REQUIRE(p.rows.size() == 1);
    CHECK(p.rows[0].kind == RowKind::Bad);
}

TEST_CASE("a bare Category column does not make Date, Description, Amount American Express") {
    const Parsed p = run(
        "Date,Description,Amount,Category\n"
        "01/05/2025,Coffee,-5.25,Food\n"
        "01/06/2025,Refund,3.00,Food\n");
    CHECK(p.layout.formatName.isEmpty());
    CHECK(p.layout.sign == Sign::Unknown);
    CHECK_FALSE(p.layout.complete());
}

TEST_CASE("a bare Type column does not make Date, Description, Amount American Express") {
    const Parsed p = run(
        "Date,Description,Amount,Type\n"
        "01/05/2025,Coffee,-5.25,Debit\n"
        "01/06/2025,Refund,3.00,Credit\n");
    CHECK(p.layout.formatName.isEmpty());
    CHECK(p.layout.sign == Sign::Unknown);
    CHECK_FALSE(p.layout.complete());
}

TEST_CASE("American Express: the documented header with Extended Details, Card Member, Account # and Reference is recognised") {
    const Parsed p = run(
        "Date,Description,Card Member,Account #,Amount,Extended Details,Appears On Your Statement As,Address,City/State,Zip Code,Country,Reference,Category\n"
        "01/05/2025,STARBUCKS STORE 123,HUY TRAN,-12345,5.25,Details,STARBUCKS,1 MAIN ST,SAN JOSE CA,95050,UNITED STATES,'320250050000000001',Restaurant-Restaurant\n"
        "01/10/2025,AUTOPAY PAYMENT - THANK YOU,HUY TRAN,-12345,-500.00,,,,,,,'320250100000000002',\n");
    CHECK(p.layout.formatName == S("American Express"));
    CHECK(p.layout.complete());
    REQUIRE(p.rows.size() == 2);
    checkSpending(p.rows[0], QDate(2025, 1, 5), "STARBUCKS STORE 123", 525);
    CHECK(p.rows[1].kind == RowKind::NotSpending);
}
