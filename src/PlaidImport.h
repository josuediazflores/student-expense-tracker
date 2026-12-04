#pragma once

// Turns Plaid sandbox /transactions/sync "added" transactions into the CSV importer's table, so
// the bank import goes through the same rows, rules and duplicate checks as a file. Model layer:
// Qt Core only.

#include "CsvImport.h"

#include <QJsonArray>

namespace PlaidImport {
constexpr char formatName[] = "Plaid sandbox";
// One record per posted transaction, in the given order: {date, name, amount, merchant_name}.
// amount is the JSON number printed with 2 decimals ("4.33", "-500.00"), keeping Plaid's sign
// (positive is money out). A null or missing merchant_name is "". Pending ones are left out.
// lines[i] = i + 1.
CsvImport::Table tableFromTransactions(const QJsonArray &transactions);
// The four columns above with no header, spending positive, named formatName.
CsvImport::Layout layout();
}  // namespace PlaidImport
