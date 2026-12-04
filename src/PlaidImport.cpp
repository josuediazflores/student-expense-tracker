#include "PlaidImport.h"

#include <QJsonObject>

namespace PlaidImport {
CsvImport::Table tableFromTransactions(const QJsonArray &transactions) {
    CsvImport::Table table;
    for (const QJsonValue &value : transactions) {
        const QJsonObject transaction = value.toObject();
        // A pending charge comes back later as a new posted one, so only posted ones count.
        if (transaction.value(QStringLiteral("pending")).toBool()) continue;
        table.records.append(QStringList{
            transaction.value(QStringLiteral("date")).toString(),
            transaction.value(QStringLiteral("name")).toString(),
            QString::number(transaction.value(QStringLiteral("amount")).toDouble(), 'f', 2),
            transaction.value(QStringLiteral("merchant_name")).toString(),
        });
        table.lines.append(int(table.records.size()));
    }
    return table;
}

CsvImport::Layout layout() {
    CsvImport::Layout layout;
    layout.formatName = QString::fromLatin1(formatName);
    layout.headerRecord = -1;
    layout.date = 0;
    layout.name = 1;
    layout.amount = 2;
    layout.merchant = 3;
    layout.sign = CsvImport::Sign::SpendingPositive;
    return layout;
}
}  // namespace PlaidImport
