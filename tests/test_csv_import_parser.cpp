// The CSV reader: RFC 4180 records, text decoding, the limits, dates and amounts. Built from
// docs/plans/csv-import.md "Reading rules" and Review Focus 4 and 5. Offline: every input is
// bytes built in the test.
#include "doctest.h"

#include "CsvImport.h"

#include <QByteArray>
#include <QDate>
#include <QString>
#include <QStringList>

using namespace CsvImport;

namespace {
QString S(const char *text) { return QString::fromUtf8(text); }
QStringList L(std::initializer_list<const char *> fields) {
    QStringList list;
    for (const char *f : fields) list << S(f);
    return list;
}

// "a,b\n" repeated `count` times.
QByteArray manyRecords(int count) {
    QByteArray bytes;
    for (int i = 0; i < count; ++i) bytes += "a,b\n";
    return bytes;
}
}  // namespace

TEST_CASE("reads plain records and splits fields on commas") {
    const Table t = readTable("Date,Description,Amount\n01/05/2025,Coffee,4.50\n");
    CHECK(t.error.isEmpty());
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[0] == L({"Date", "Description", "Amount"}));
    CHECK(t.records[1] == L({"01/05/2025", "Coffee", "4.50"}));
}

TEST_CASE("keeps the last record when the file has no final line break") {
    const Table t = readTable("a,b\nc,d");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[1] == L({"c", "d"}));
}

TEST_CASE("a quoted field keeps its commas") {
    const Table t = readTable("Name,Amount\n\"Smith, Jones & Co\",5.00\n");
    REQUIRE(t.records.size() == 2);
    REQUIRE(t.records[1].size() == 2);
    CHECK(t.records[1][0] == S("Smith, Jones & Co"));
    CHECK(t.records[1][1] == S("5.00"));
}

TEST_CASE("a doubled quote inside quotes is one quote character") {
    const Table t = readTable("Name,Amount\n\"The \"\"Best\"\" Pizza\",5.00\n");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[1][0] == S("The \"Best\" Pizza"));
}

TEST_CASE("a line break inside quotes stays inside one field") {
    const Table t = readTable("Name,Amount\n\"Line one\nLine two\",5.00\nnext,1.00\n");
    REQUIRE(t.records.size() == 3);
    CHECK(t.records[1][0] == S("Line one\nLine two"));
    CHECK(t.records[1][1] == S("5.00"));
    CHECK(t.records[2] == L({"next", "1.00"}));
}

TEST_CASE("a field mixing a break, a comma and a doubled quote reads whole (Review Focus 4)") {
    const Table t = readTable("Name,Amount\n\"Cafe \"\"Uno\"\",\nBerkeley\",9.99\n");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[1][0] == S("Cafe \"Uno\",\nBerkeley"));
    CHECK(t.records[1][1] == S("9.99"));
}

TEST_CASE("CRLF, LF and CR line ends give the same records") {
    const Table crlf = readTable("a,b\r\nc,d\r\ne,f\r\n");
    const Table lf = readTable("a,b\nc,d\ne,f\n");
    const Table cr = readTable("a,b\rc,d\re,f\r");
    REQUIRE(lf.records.size() == 3);
    CHECK(crlf.records == lf.records);
    CHECK(cr.records == lf.records);
    CHECK(crlf.lines == lf.lines);
    CHECK(cr.lines == lf.lines);
}

TEST_CASE("blank lines are skipped") {
    const Table t = readTable("a,b\n\n\nc,d\n\n");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[0] == L({"a", "b"}));
    CHECK(t.records[1] == L({"c", "d"}));
}

TEST_CASE("a UTF-8 byte order mark is stripped so the first header reads Date") {
    const Table t = readTable("\xEF\xBB\xBF"
                              "Date,Description,Amount\n01/05/2025,Coffee,4.50\n");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[0][0] == S("Date"));
    CHECK(t.records[0][0].size() == 4);
}

TEST_CASE("UTF-8 text decodes to the right characters") {
    const Table t = readTable("Name\nCaf\xC3\xA9 Uno\n");
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[1][0] == S("Caf\xC3\xA9 Uno"));
}

TEST_CASE("a Windows-1252 file decodes Caf\\xe9 to Cafe with an accent (Review Focus 5)") {
    const Table t = readTable("Name\nCaf\xE9\n");
    CHECK(t.error.isEmpty());
    REQUIRE(t.records.size() == 2);
    CHECK(t.records[1][0] == S("Caf\xC3\xA9"));
    CHECK(t.records[1][0].size() == 4);
}

TEST_CASE("a NUL byte makes the whole file an error (Review Focus 5)") {
    QByteArray bytes("Date,Description,Amount\n01/05/2025,Cof");
    bytes.append('\0');
    bytes += "fee,4.50\n";
    const Table t = readTable(bytes);
    CHECK_FALSE(t.error.isEmpty());
    CHECK(t.records.isEmpty());
}

TEST_CASE("more than maxDataRows + 20 records is an error; exactly that many is fine") {
    const Table fine = readTable(manyRecords(maxDataRows + 20));
    CHECK(fine.error.isEmpty());
    CHECK(fine.records.size() == maxDataRows + 20);

    const Table tooMany = readTable(manyRecords(maxDataRows + 21));
    CHECK_FALSE(tooMany.error.isEmpty());
}

TEST_CASE("an unterminated quote keeps the earlier records and ends in one last record") {
    const Table t = readTable("a,b\nc,d\ne,\"never closed\nf,g\nh,i\n");
    REQUIRE(t.records.size() == 3);
    CHECK(t.records[0] == L({"a", "b"}));
    CHECK(t.records[1] == L({"c", "d"}));
    CHECK(t.lines.size() == 3);
    CHECK(t.lines[2] == 3);
}

TEST_CASE("lines holds the 1-based start line of each record") {
    const Table t = readTable("h1,h2\n\nx,y\nz,w\n");
    REQUIRE(t.records.size() == 3);
    REQUIRE(t.lines.size() == 3);
    CHECK(t.lines[0] == 1);
    CHECK(t.lines[1] == 3);  // the blank line 2 is skipped but still counted
    CHECK(t.lines[2] == 4);
}

TEST_CASE("a record with a break inside quotes shifts the next record's line number") {
    const Table t = readTable("a,b\n\"x\ny\",z\nc,d\n");
    REQUIRE(t.lines.size() == 3);
    CHECK(t.lines[0] == 1);
    CHECK(t.lines[1] == 2);
    CHECK(t.lines[2] == 4);
}

TEST_CASE("an empty file has no records") {
    const Table t = readTable(QByteArray());
    CHECK(t.records.isEmpty());
}

TEST_CASE("parseDate reads MM/DD/YYYY, M/D/YYYY and ISO dates") {
    CHECK(parseDate(S("01/05/2025")) == QDate(2025, 1, 5));
    CHECK(parseDate(S("1/5/2025")) == QDate(2025, 1, 5));
    CHECK(parseDate(S("2025-01-05")) == QDate(2025, 1, 5));
    CHECK(parseDate(S("12/31/2025")) == QDate(2025, 12, 31));
    CHECK(parseDate(S("  01/05/2025 ")) == QDate(2025, 1, 5));
}

TEST_CASE("parseDate reads month first, never day first") {
    CHECK(parseDate(S("03/04/2025")) == QDate(2025, 3, 4));
}

TEST_CASE("parseDate accepts a leap day only in a leap year") {
    CHECK(parseDate(S("02/29/2024")) == QDate(2024, 2, 29));
    CHECK_FALSE(parseDate(S("02/29/2025")).has_value());
}

TEST_CASE("parseDate rejects impossible dates and other layouts") {
    CHECK_FALSE(parseDate(S("13/01/2025")).has_value());
    CHECK_FALSE(parseDate(S("02/30/2025")).has_value());
    CHECK_FALSE(parseDate(S("2025/01/05")).has_value());
    CHECK_FALSE(parseDate(S("01-05-25")).has_value());
    CHECK_FALSE(parseDate(S("")).has_value());
    CHECK_FALSE(parseDate(S("Jan 5, 2025")).has_value());
    CHECK_FALSE(parseDate(S("2025-13-01")).has_value());
}

TEST_CASE("parseAmount reads dollars, thousands commas, signs and parentheses") {
    REQUIRE(parseAmount(S("$1,234.56")).has_value());
    CHECK(*parseAmount(S("$1,234.56")) == 123456);
    REQUIRE(parseAmount(S("(12.50)")).has_value());
    CHECK(*parseAmount(S("(12.50)")) == -1250);
    REQUIRE(parseAmount(S("+5")).has_value());
    CHECK(*parseAmount(S("+5")) == 500);
    REQUIRE(parseAmount(S("-0.5")).has_value());
    CHECK(*parseAmount(S("-0.5")) == -50);
}

TEST_CASE("parseAmount keeps the sign and trims spaces") {
    REQUIRE(parseAmount(S("-20.54")).has_value());
    CHECK(*parseAmount(S("-20.54")) == -2054);
    REQUIRE(parseAmount(S("  4000.00 ")).has_value());
    CHECK(*parseAmount(S("  4000.00 ")) == 400000);
    REQUIRE(parseAmount(S("-$3.00")).has_value());
    CHECK(*parseAmount(S("-$3.00")) == -300);
    REQUIRE(parseAmount(S("12")).has_value());
    CHECK(*parseAmount(S("12")) == 1200);
}

TEST_CASE("parseAmount rejects three decimals, a decimal comma, words and blanks") {
    CHECK_FALSE(parseAmount(S("1.234")).has_value());
    CHECK_FALSE(parseAmount(S("12,34")).has_value());
    CHECK_FALSE(parseAmount(S("abc")).has_value());
    CHECK_FALSE(parseAmount(S("")).has_value());
    CHECK_FALSE(parseAmount(S("   ")).has_value());
    CHECK_FALSE(parseAmount(S("1.2.3")).has_value());
}

TEST_CASE("readRows marks a row with more than maxFields fields Bad") {
    QStringList wide;
    for (int i = 0; i < maxFields + 1; ++i) wide << S("x");
    Table table;
    table.records = {L({"Date", "Description", "Amount"}), wide};
    table.lines = {1, 2};
    Layout layout;
    layout.headerRecord = 0;
    layout.date = 0;
    layout.name = 1;
    layout.amount = 2;
    layout.sign = Sign::SpendingNegative;
    const QVector<Row> rows = readRows(table, layout);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].kind == RowKind::Bad);
    CHECK(rows[0].line == 2);
    CHECK_FALSE(rows[0].reason.isEmpty());
}

TEST_CASE("a lone quote after the last complete row keeps that row readable") {
    const Table table = readTable("Date,Description,Amount\n01/05/2025,Coffee,-4.50\n\"");
    REQUIRE(table.records.size() >= 2);
    Layout layout = detectLayout(table);
    layout.headerRecord = 0;
    layout.date = 0;
    layout.name = 1;
    layout.amount = 2;
    layout.sign = Sign::SpendingNegative;
    const QVector<Row> rows = readRows(table, layout);
    REQUIRE_FALSE(rows.isEmpty());
    CHECK(rows[0].name == S("Coffee"));
    CHECK(rows[0].kind == RowKind::Spending);
    CHECK(rows[0].amount == 450);
}
