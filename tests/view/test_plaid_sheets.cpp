// The Plaid import sheets, checked offscreen through the objectNames promised in
// docs/plans/plaid-import.md "View": the Import choice by state, the keys sheet's Save, and a
// fake-client fetch carried through previewBankImport into the import sheet. Built from that
// plan; never exec()/ask(), only show()/click()/processEvents.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "PlaidClient.h"
#include "view/AskSheet.h"
#include "view/ImportSheet.h"
#include "view/PlaidSheets.h"

#include <QApplication>
#include <QByteArray>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QString>
#include <QTemporaryDir>
#include <QWidget>

#include <deque>
#include <functional>
#include <memory>

namespace {
QString S(const char *text) { return QString::fromUtf8(text); }

// Answers synchronously from a queue, like the fake in tests/test_plaid_client.cpp.
class FakeTransport : public PlaidTransport {
public:
    std::deque<PlaidReply> replies;
    void post(const QString &, const QJsonObject &, const QString &, const QString &,
              std::function<void(const PlaidReply &)> done) override {
        PlaidReply reply;
        reply.networkError = true;
        if (!replies.empty()) {
            reply = replies.front();
            replies.pop_front();
        }
        done(reply);
    }
};

PlaidReply json(const QJsonObject &o) {
    PlaidReply r;
    r.status = 200;
    r.body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return r;
}

QJsonObject txn(const char *id, const char *name, double amount) {
    return QJsonObject{{"transaction_id", S(id)}, {"date", "2026-11-28"}, {"name", S(name)},
                       {"merchant_name", QJsonValue(QJsonValue::Null)}, {"amount", amount}, {"pending", false}};
}

struct Fixture {
    QWidget parent;
    Fixture() {
        parent.resize(375, 812);
        parent.show();
    }
};

QPushButton *button(AskSheet &sheet, const char *name) { return sheet.findChild<QPushButton *>(name); }

QLineEdit *field(AskSheet &sheet, const char *name) {
    QLineEdit *edit = sheet.findChild<QLineEdit *>(name);
    REQUIRE(edit != nullptr);
    return edit;
}
}  // namespace

TEST_CASE("Plaid view: the choice sheet offers CSV and the bank") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makeImportChoiceSheet(&f.parent, false, false);
    REQUIRE(sheet != nullptr);
    QPushButton *csv = button(*sheet, "importFromCsv");
    QPushButton *bank = button(*sheet, "importFromBank");
    REQUIRE(csv != nullptr);
    REQUIRE(bank != nullptr);
    CHECK(csv->text().contains("CSV"));
    CHECK(bank->text().contains("Plaid sandbox"));
}

TEST_CASE("Plaid view: Disconnect bank shows only when a bank is connected") {
    Fixture f;
    std::unique_ptr<AskSheet> off = makeImportChoiceSheet(&f.parent, false, false);
    CHECK(button(*off, "importDisconnectBank") == nullptr);
    std::unique_ptr<AskSheet> on = makeImportChoiceSheet(&f.parent, true, false);
    QPushButton *disconnect = button(*on, "importDisconnectBank");
    REQUIRE(disconnect != nullptr);
    CHECK(disconnect->text().contains("Disconnect bank"));
}

TEST_CASE("Plaid view: Remove Plaid keys shows only when keys are saved") {
    Fixture f;
    std::unique_ptr<AskSheet> off = makeImportChoiceSheet(&f.parent, false, false);
    CHECK(button(*off, "importRemoveKeys") == nullptr);
    std::unique_ptr<AskSheet> on = makeImportChoiceSheet(&f.parent, false, true);
    QPushButton *remove = button(*on, "importRemoveKeys");
    REQUIRE(remove != nullptr);
    CHECK(remove->text().contains("Remove Plaid keys"));
}

TEST_CASE("Plaid view: the connected and keys-saved choices are independent and keep the main two") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makeImportChoiceSheet(&f.parent, true, true);
    CHECK(button(*sheet, "importFromCsv") != nullptr);
    CHECK(button(*sheet, "importFromBank") != nullptr);
    CHECK(button(*sheet, "importDisconnectBank") != nullptr);
    CHECK(button(*sheet, "importRemoveKeys") != nullptr);
}

TEST_CASE("Plaid view: the keys sheet has a client ID field, a masked secret field and Save") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makePlaidKeysSheet(&f.parent);
    REQUIRE(sheet != nullptr);
    QLineEdit *id = field(*sheet, "plaidClientIdField");
    QLineEdit *secret = field(*sheet, "plaidSecretField");
    CHECK(id->echoMode() == QLineEdit::Normal);
    CHECK(secret->echoMode() == QLineEdit::Password);
    CHECK(button(*sheet, "plaidKeysSave") != nullptr);
}

TEST_CASE("Plaid view: Save with one empty field keeps the keys sheet open") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makePlaidKeysSheet(&f.parent);
    sheet->show();
    QApplication::processEvents();
    REQUIRE(sheet->isVisible());
    QPushButton *save = button(*sheet, "plaidKeysSave");
    REQUIRE(save != nullptr);

    save->click();  // both empty
    QApplication::processEvents();
    CHECK(sheet->isVisible());

    field(*sheet, "plaidClientIdField")->setText("client-id-1234");  // secret still empty
    save->click();
    QApplication::processEvents();
    CHECK(sheet->isVisible());
}

TEST_CASE("Plaid view: Save with only the secret filled keeps the keys sheet open") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makePlaidKeysSheet(&f.parent);
    sheet->show();
    QApplication::processEvents();
    field(*sheet, "plaidSecretField")->setText("sekret-9876");
    button(*sheet, "plaidKeysSave")->click();
    QApplication::processEvents();
    CHECK(sheet->isVisible());
}

TEST_CASE("Plaid view: Save with both fields filled closes the keys sheet") {
    Fixture f;
    std::unique_ptr<AskSheet> sheet = makePlaidKeysSheet(&f.parent);
    sheet->show();
    QApplication::processEvents();
    REQUIRE(sheet->isVisible());
    field(*sheet, "plaidClientIdField")->setText("client-id-1234");
    field(*sheet, "plaidSecretField")->setText("sekret-9876");
    button(*sheet, "plaidKeysSave")->click();
    QApplication::processEvents();
    CHECK_FALSE(sheet->isVisible());
    QPushButton *clicked = sheet->clickedChoice();
    CHECK(clicked == button(*sheet, "plaidKeysSave"));
}

TEST_CASE("Plaid view: a fetched bank import shows one row per spending transaction and Import 3 expenses") {
    qunsetenv("PLAID_CLIENT_ID");
    qunsetenv("PLAID_SECRET");
    QTemporaryDir dir;
    QSettings settings(dir.filePath("plaid.ini"), QSettings::IniFormat);
    PlaidSettings::saveKeys(settings, S("client-id-1234"), S("sekret-9876"));
    FakeTransport transport;
    transport.replies.push_back(json(QJsonObject{{"public_token", "public-sandbox-abc"}}));
    transport.replies.push_back(json(QJsonObject{{"access_token", "access-sandbox-xyz"}, {"item_id", "item-1"}}));
    transport.replies.push_back(json(QJsonObject{
        {"added", QJsonArray{txn("t1", "Corner Cafe", 4.33), txn("t2", "Payroll", -500.0), txn("t3", "Gym", 20.0),
                             txn("t4", "Bookstore", 31.5)}},
        {"modified", QJsonArray()},
        {"removed", QJsonArray()},
        {"next_cursor", "cursor-1"},
        {"has_more", false},
        {"transactions_update_status", "HISTORICAL_UPDATE_COMPLETE"}}));

    PlaidClient client(transport, settings);
    client.setRetryDelays({0, 0, 0});
    PlaidFetch fetched;
    bool finished = false;
    client.fetch([&](const PlaidFetch &f) {
        fetched = f;
        finished = true;
    });
    QElapsedTimer timer;
    timer.start();
    while (!finished && timer.elapsed() < 5000) QApplication::processEvents();
    REQUIRE(finished);
    REQUIRE(fetched.error.isEmpty());

    BudgetModel model;
    BudgetController controller{model};
    const ImportPreview preview = controller.previewBankImport(fetched.added);
    REQUIRE(preview.rows.size() == 3);

    ImportSheet sheet;
    sheet.showPreview(preview);
    CHECK(sheet.findChildren<QWidget *>("importSheetRow").size() == 3);
    QPushButton *confirm = sheet.findChild<QPushButton *>("importConfirm");
    REQUIRE(confirm != nullptr);
    CHECK(confirm->isEnabled());
    CHECK(confirm->text().contains("3"));
}
