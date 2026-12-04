#pragma once

// The Import button's sheets for the Plaid sandbox bank import: where to import from, and the
// sandbox keys. Widgets only, so the view tests check them without the app.

#include "AskSheet.h"

#include <memory>

// The Import button's choice. objectNames: importFromCsv "From a CSV file", importFromBank
// "From your bank (Plaid sandbox)", importDisconnectBank "Disconnect bank" (only when
// connected), importRemoveKeys "Remove Plaid keys" (only when keys are saved).
std::unique_ptr<AskSheet> makeImportChoiceSheet(QWidget *parent, bool connected, bool keysSaved);
// Asks for the sandbox client ID (plaidClientIdField) and secret (plaidSecretField, masked).
// Save (plaidKeysSave) closes only when both are filled; Cancel closes.
std::unique_ptr<AskSheet> makePlaidKeysSheet(QWidget *parent);
