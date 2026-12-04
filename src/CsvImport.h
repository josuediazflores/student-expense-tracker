#pragma once

// Reads a bank or card CSV export into rows of date, name and amount. Model layer: Qt Core
// only. The importer decides which rows are spending and which are not; the Controller
// decides which are new.

#include "DecimalCents.h"

#include <QByteArray>
#include <QDate>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace CsvImport {
constexpr qint64 maxFileBytes = 2 * 1024 * 1024;
constexpr int maxDataRows = 2000;
constexpr int maxFields = 64;
constexpr int maxFieldLength = 1000;
// The whole-file error for more than maxDataRows rows, from readTable or the preview.
constexpr char tooManyRowsMessage[] =
    "This file has more than 2,000 rows. Export a shorter date range.";

struct Table {
    QVector<QStringList> records;
    QVector<int> lines;  // the file line each record starts on
    QString error;       // whole-file problem; records are empty then
    // The last record ran to the end of the file inside quotes, so readRows reports it Bad.
    bool unclosedQuote = false;
};
// BOM, decoding, RFC 4180 quoting and the limits above.
Table readTable(const QByteArray &bytes);

enum class Sign { Unknown, SpendingNegative, SpendingPositive };
struct Layout {
    QString formatName;     // a name from knownFormatNames(), or empty when matched by hand
    int headerRecord = -1;  // index into Table::records; -1 = no header
    int date = -1, name = -1, amount = -1, debit = -1, credit = -1;
    int type = -1;          // Chase card / Apple Card Type, own export Type
    int category = -1;      // own export Category
    int merchant = -1;      // Apple Card Merchant, preferred over name when filled
    Sign sign = Sign::Unknown;
    // A date, and an amount with a known sign or both debit and credit.
    bool complete() const;
};
Layout detectLayout(const Table &table);
// The ten formats detectLayout knows, in its order.
const QStringList &knownFormatNames();

std::optional<QDate> parseDate(const QString &text);
// Signed: a leading minus or parentheses make it negative.
std::optional<DecimalCents> parseAmount(const QString &text);

enum class RowKind { Spending, NotSpending, Bad };
struct Row {
    int line;
    RowKind kind;
    QDate date;
    QString name;
    DecimalCents amount;
    QString category;
    QString reason;  // why a Bad row is bad
};
QVector<Row> readRows(const Table &table, const Layout &layout);
}  // namespace CsvImport
