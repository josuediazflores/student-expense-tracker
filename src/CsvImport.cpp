#include "CsvImport.h"

#include "BudgetModel.h"

#include <QRegularExpression>
#include <QStringDecoder>

namespace CsvImport {

namespace {

// One bank's export. Header names are written as the bank does and compared trimmed and
// ignoring case; an empty one means the format has no such column.
struct Format {
    QString formatName;
    Sign sign;
    const char *signature;  // comma-separated names that must all be in the header
    const char *date, *name, *amount;
    const char *debit = "", *credit = "", *type = "", *category = "", *merchant = "";
    const char *anyOf = "";             // when set, at least one of these must be there too
    const char *notSpendingTypes = "";  // Type values that are never spending
    const char *spendingType = "";      // when set, rows of any other Type are not spending
    bool fractionsOfCents = false;      // the amount may have more than two decimals
};

// The largest amount a row may have: $1,000,000,000, far above any real expense and far below
// what qint64 cents can hold.
constexpr qint64 maxAmountCents = 100'000'000'000;

// In the plan's table order. Each signature needs a column no earlier one has, so the first
// match is the right one: the app's own export and the bank-specific headers share no
// signature, and Bank of America checking (Running Bal.) comes before American Express.
const QVector<Format> &formats() {
    static const QVector<Format> table = [] {
        Format chaseCard{QStringLiteral("Chase card"), Sign::SpendingNegative,
                         "Transaction Date,Post Date,Description,Type,Amount", "Transaction Date",
                         "Description", "Amount"};
        chaseCard.type = "Type";
        chaseCard.notSpendingTypes = "Payment,Return";

        // The Details column is not trusted: the sign alone decides.
        const Format chaseChecking{QStringLiteral("Chase checking"), Sign::SpendingNegative,
                                   "Details,Posting Date,Description,Amount,Balance",
                                   "Posting Date", "Description", "Amount"};
        const Format boaChecking{QStringLiteral("Bank of America checking"), Sign::SpendingNegative,
                                 "Date,Description,Amount,Running Bal.", "Date", "Description",
                                 "Amount"};
        const Format boaCard{QStringLiteral("Bank of America card"), Sign::SpendingNegative,
                             "Posted Date,Reference Number,Payee,Amount", "Posted Date", "Payee",
                             "Amount"};
        // No header: recognised by its shape in detectLayout.
        const Format wellsFargo{QStringLiteral("Wells Fargo"), Sign::SpendingNegative, "", "",
                                "", ""};

        // A filled Debit reads as a plus amount and a filled Credit as a minus one.
        Format capitalOne{QStringLiteral("Capital One"), Sign::SpendingPositive,
                          "Transaction Date,Posted Date,Card No.,Description,Debit,Credit",
                          "Transaction Date", "Description", ""};
        capitalOne.debit = "Debit";
        capitalOne.credit = "Credit";

        const Format discover{QStringLiteral("Discover"), Sign::SpendingPositive,
                              "Trans. Date,Post Date,Description,Amount", "Trans. Date",
                              "Description", "Amount"};

        Format appleCard{QStringLiteral("Apple Card"), Sign::SpendingPositive,
                         "Transaction Date,Clearing Date,Description,Merchant,Type,Amount (USD)",
                         "Transaction Date", "Description", "Amount (USD)"};
        appleCard.merchant = "Merchant";
        appleCard.type = "Type";
        appleCard.notSpendingTypes = "Payment,Credit";

        Format amex{QStringLiteral("American Express"), Sign::SpendingPositive,
                    "Date,Description,Amount", "Date", "Description", "Amount"};
        // Only columns other banks do not use: a bare Category or Type is not enough.
        amex.anyOf = "Extended Details,Appears On Your Statement As,Card Member,Account #,Reference";

        // This app's own export: no name column, and its Category is kept.
        Format ownExport{QStringLiteral("SCU Student Budget"), Sign::SpendingPositive,
                         "Type,Category,Amount (USD),Expense date", "Expense date", "",
                         "Amount (USD)"};
        ownExport.type = "Type";
        ownExport.category = "Category";
        ownExport.spendingType = "Expense";
        ownExport.fractionsOfCents = true;  // the export keeps fractions of a cent

        return QVector<Format>{chaseCard, chaseChecking, boaChecking, boaCard, wellsFargo,
                               capitalOne, discover, appleCard, amex, ownExport};
    }();
    return table;
}

const Format *formatNamed(const QString &formatName) {
    for (const Format &format : formats())
        if (!formatName.isEmpty() && format.formatName == formatName) return &format;
    return nullptr;
}

QStringList namesIn(const char *list) {
    QStringList names = QString::fromLatin1(list).toLower().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString &name : names) name = name.trimmed();
    return names;
}

// The first of the comma-separated names found in the header, or -1.
int firstColumn(const QStringList &header, const char *names) {
    for (const QString &name : namesIn(names)) {
        const qsizetype index = header.indexOf(name);
        if (index >= 0) return static_cast<int>(index);
    }
    return -1;
}

bool matches(const Format &format, const QStringList &header) {
    const QStringList required = namesIn(format.signature);
    if (required.isEmpty()) return false;
    for (const QString &name : required)
        if (!header.contains(name)) return false;
    return !*format.anyOf || firstColumn(header, format.anyOf) >= 0;
}

Layout layoutFor(const Format &format, const QStringList &header, int headerRecord) {
    Layout layout;
    layout.formatName = format.formatName;
    layout.headerRecord = headerRecord;
    layout.sign = format.sign;
    layout.date = firstColumn(header, format.date);
    layout.name = firstColumn(header, format.name);
    layout.amount = firstColumn(header, format.amount);
    layout.debit = firstColumn(header, format.debit);
    layout.credit = firstColumn(header, format.credit);
    layout.type = firstColumn(header, format.type);
    layout.category = firstColumn(header, format.category);
    layout.merchant = firstColumn(header, format.merchant);
    return layout;
}

QStringList normalizedHeader(const QStringList &record) {
    QStringList header;
    for (const QString &field : record) header << field.trimmed().toLower();
    return header;
}

// Wells Fargo has no header: date, amount, "*", a blank or check number, description.
bool looksLikeWellsFargo(const QStringList &record) {
    return record.size() == 5 && parseDate(record.at(0)) && parseAmount(record.at(1)) &&
           record.at(2).trimmed() == QLatin1String("*");
}

bool isSpending(const DecimalCents &amount, Sign sign) {
    return sign == Sign::SpendingNegative ? amount.isNegative() : !amount.isNegative();
}

// An optional "(...)" or sign, an optional "$", then digits with optional thousands commas and
// at most two decimals, or any number of them when fractionsOfCents.
std::optional<DecimalCents> parseDollars(const QString &text, bool fractionsOfCents) {
    static const QRegularExpression cents(QStringLiteral(
        "^(\\()?([+-])?\\$?((?:\\d{1,3}(?:,\\d{3})+|\\d+)(?:\\.\\d{1,2})?)(\\))?$"));
    static const QRegularExpression anyDecimals(QStringLiteral(
        "^(\\()?([+-])?\\$?((?:\\d{1,3}(?:,\\d{3})+|\\d+)(?:\\.\\d+)?)(\\))?$"));
    const QRegularExpressionMatch m = (fractionsOfCents ? anyDecimals : cents).match(text.trimmed());
    if (!m.hasMatch() || m.captured(1).isEmpty() != m.captured(4).isEmpty()) return std::nullopt;
    const bool negative = !m.captured(1).isEmpty() || m.captured(2) == QLatin1String("-");
    const std::optional<DecimalCents> dollars =
        DecimalCents::fromDollars(m.captured(3).remove(QLatin1Char(',')));
    if (!dollars) return std::nullopt;
    return negative ? DecimalCents() - *dollars : *dollars;
}

DecimalCents magnitude(const DecimalCents &amount) {
    return amount.isNegative() ? DecimalCents() - amount : amount;
}

QString cleanName(const QString &text) {
    return text.simplified().left(maxExpenseNameLength).trimmed();
}

Row readRow(const QStringList &record, int line, const Layout &layout, const Format *format,
            bool unclosedQuote) {
    Row row{line, RowKind::Bad, QDate(), QString(), DecimalCents(), QString(), QString()};
    const auto bad = [&row](const char *reason) {
        row.reason = QString::fromLatin1(reason);
        return row;
    };
    if (unclosedQuote) return bad("a quote is never closed");
    if (record.size() > maxFields) return bad("too many values");
    for (const QString &field : record)
        if (field.size() > maxFieldLength) return bad("a value is too long");

    const auto value = [&record](int column) {
        return column >= 0 && column < record.size() ? record.at(column).trimmed() : QString();
    };
    const QString merchant = value(layout.merchant);
    row.name = cleanName(merchant.isEmpty() ? value(layout.name) : merchant);
    row.category = value(layout.category);

    if (format && layout.type >= 0) {
        const QString type = value(layout.type).toLower();
        const QStringList spendingType = namesIn(format->spendingType);
        if ((!spendingType.isEmpty() && !spendingType.contains(type)) ||
            namesIn(format->notSpendingTypes).contains(type)) {
            row.kind = RowKind::NotSpending;
            return row;
        }
    }

    const QString dateText = value(layout.date);
    if (dateText.isEmpty()) return bad("no date");
    const std::optional<QDate> date = parseDate(dateText);
    if (!date) return bad("the date isn't readable");
    row.date = *date;

    std::optional<DecimalCents> amount;
    // Money out chosen by hand with no Money in column reads on its own: a blank cell is no amount.
    if (layout.debit >= 0 && (layout.credit >= 0 || layout.amount < 0)) {
        const QString debit = value(layout.debit);
        const QString credit = value(layout.credit);
        if (debit.isEmpty() && credit.isEmpty()) return bad("no amount");
        if (!debit.isEmpty() && !credit.isEmpty()) return bad("both Debit and Credit are filled");
        amount = parseAmount(debit.isEmpty() ? credit : debit);
        // Columns picked by hand: the column says money out or in, whatever sign is typed in it.
        // A known bank's amounts keep their sign, which the format's Sign reads.
        if (amount && !format) amount = debit.isEmpty() ? DecimalCents() - magnitude(*amount) : magnitude(*amount);
        else if (amount && debit.isEmpty()) amount = DecimalCents() - *amount;
    } else {
        const QString text = value(layout.amount);
        if (text.isEmpty()) return bad("no amount");
        amount = parseDollars(text, format && format->fractionsOfCents);
    }
    if (!amount) return bad("the amount isn't readable");
    if (magnitude(*amount) > DecimalCents(maxAmountCents)) return bad("the amount is too large");
    if (*amount == DecimalCents()) return bad("amount is $0.00");

    if (!isSpending(*amount, layout.sign)) {
        row.kind = RowKind::NotSpending;
        row.amount = *amount;
        return row;
    }
    row.kind = RowKind::Spending;
    row.amount = magnitude(*amount);
    return row;
}

}  // namespace

Table readTable(const QByteArray &bytes) {
    Table table;
    if (bytes.contains('\0')) {
        table.error = QStringLiteral("This isn't a CSV file.");
        return table;
    }
    const QByteArray body = bytes.startsWith("\xEF\xBB\xBF") ? bytes.mid(3) : bytes;
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8.decode(body);
    // Not valid UTF-8: most likely a Windows export, whose letters Latin-1 reads the same.
    if (utf8.hasError()) text = QString::fromLatin1(body);

    QStringList record;
    QString field;
    bool inQuotes = false;
    int line = 1;
    int recordLine = 1;
    const auto endRecord = [&] {
        record << field;
        field.clear();
        const bool blank = record.size() == 1 && record.first().isEmpty();
        if (!blank) {
            table.records << record;
            table.lines << recordLine;
        }
        record.clear();
    };

    const qsizetype size = text.size();
    for (qsizetype i = 0; i < size && table.records.size() <= maxDataRows + 20; ++i) {
        const QChar c = text.at(i);
        const bool crlf = c == QLatin1Char('\r') && i + 1 < size && text.at(i + 1) == QLatin1Char('\n');
        const bool lineEnd = c == QLatin1Char('\n') || c == QLatin1Char('\r');
        if (inQuotes) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < size && text.at(i + 1) == QLatin1Char('"')) {
                    field += c;
                    ++i;
                } else {
                    inQuotes = false;
                }
                continue;
            }
            field += c;
            if (crlf) field += text.at(++i);
            if (lineEnd) ++line;
            continue;
        }
        if (c == QLatin1Char('"') && field.isEmpty()) {
            inQuotes = true;
        } else if (c == QLatin1Char(',')) {
            record << field;
            field.clear();
        } else if (lineEnd) {
            if (crlf) ++i;
            endRecord();
            recordLine = ++line;
        } else {
            field += c;
        }
    }
    if (table.records.size() > maxDataRows + 20) {
        table = Table();
        table.error = QString::fromLatin1(tooManyRowsMessage);
        return table;
    }
    if (inQuotes || !record.isEmpty() || !field.isEmpty()) {
        const qsizetype before = table.records.size();
        endRecord();
        // A lone quote after the last row adds no record, so it must not mark the row before it.
        table.unclosedQuote = inQuotes && table.records.size() > before;
    }
    return table;
}

bool Layout::complete() const {
    return date >= 0 && ((amount >= 0 && sign != Sign::Unknown) || (debit >= 0 && credit >= 0));
}

Layout detectLayout(const Table &table) {
    // Summary lines may come before the header (Bank of America checking).
    const int scan = static_cast<int>(qMin<qsizetype>(table.records.size(), 15));
    for (int r = 0; r < scan; ++r) {
        const QStringList header = normalizedHeader(table.records.at(r));
        for (const Format &format : formats())
            if (matches(format, header)) return layoutFor(format, header, r);
    }

    Layout layout;
    if (table.records.isEmpty()) return layout;
    if (looksLikeWellsFargo(table.records.first())) {
        for (const Format &format : formats()) {
            if (*format.signature) continue;
            layout.formatName = format.formatName;
            layout.sign = format.sign;
        }
        layout.date = 0;
        layout.amount = 1;
        layout.name = 4;
        return layout;
    }

    // Unknown: guess the columns from common names for the Match the columns step. The sign
    // stays unknown, since banks sharing these names disagree on it.
    const QStringList header = normalizedHeader(table.records.first());
    layout.headerRecord = 0;
    layout.date = firstColumn(header, "Date,Transaction Date,Trans. Date,Posted Date,Posting Date,Post Date");
    layout.name = firstColumn(header, "Description,Payee,Merchant,Name");
    layout.amount = firstColumn(header, "Amount,Amount (USD)");
    layout.debit = firstColumn(header, "Debit,Withdrawal,Withdrawals");
    layout.credit = firstColumn(header, "Credit,Deposit,Deposits");
    return layout;
}

const QStringList &knownFormatNames() {
    static const QStringList names = [] {
        QStringList list;
        for (const Format &format : formats()) list << format.formatName;
        return list;
    }();
    return names;
}

std::optional<QDate> parseDate(const QString &text) {
    static const QRegularExpression usDate(QStringLiteral("^(\\d{1,2})/(\\d{1,2})/(\\d{4})$"));
    static const QRegularExpression isoDate(QStringLiteral("^(\\d{4})-(\\d{2})-(\\d{2})$"));
    const QString trimmed = text.trimmed();
    QDate date;
    if (const QRegularExpressionMatch m = usDate.match(trimmed); m.hasMatch())
        date = QDate(m.captured(3).toInt(), m.captured(1).toInt(), m.captured(2).toInt());
    else if (const QRegularExpressionMatch m = isoDate.match(trimmed); m.hasMatch())
        date = QDate(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt());
    if (!date.isValid()) return std::nullopt;
    return date;
}

std::optional<DecimalCents> parseAmount(const QString &text) { return parseDollars(text, false); }

QVector<Row> readRows(const Table &table, const Layout &layout) {
    const Format *format = formatNamed(layout.formatName);
    QVector<Row> rows;
    const int last = static_cast<int>(table.records.size()) - 1;
    for (int r = layout.headerRecord + 1; r <= last; ++r)
        rows << readRow(table.records.at(r), table.lines.at(r), layout, format,
                        table.unclosedQuote && r == last);
    return rows;
}

}  // namespace CsvImport
