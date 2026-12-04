#include "CsvImport.h"

namespace CsvImport {

Table readTable(const QByteArray &) { return {}; }

bool Layout::complete() const { return false; }

Layout detectLayout(const Table &) { return {}; }

const QStringList &knownFormatNames() {
    static const QStringList names;
    return names;
}

std::optional<QDate> parseDate(const QString &) { return std::nullopt; }

std::optional<DecimalCents> parseAmount(const QString &) { return std::nullopt; }

QVector<Row> readRows(const Table &, const Layout &) { return {}; }

}  // namespace CsvImport
