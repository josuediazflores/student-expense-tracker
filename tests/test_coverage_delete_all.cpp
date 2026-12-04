// Coverage for Delete all data: rules, switched-off built-in rules, section folds and
// subscriptions are cleared in memory and in the file, and an empty export is only a header.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QFile>
#include <QString>

#include <memory>

using namespace persistence_test;

namespace {
struct CoverageDeleteSession {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store = std::make_unique<BudgetStore>(tmp.path());
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    CoverageDeleteSession() {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(QDate(2026, 12, 3)));
    }
    void closeStore() {
        controller.setStore(nullptr);
        store.reset();
    }
};
}  // namespace

TEST_CASE("Delete all data: rules, switched-off built-in rules, folds and subscriptions are gone after the app restarts") {
    CoverageDeleteSession s;
    REQUIRE(s.controller.addRule("walmart", "Shopping", false));
    REQUIRE(s.controller.setBuiltInRuleEnabled("Target", false));
    REQUIRE(s.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    REQUIRE(s.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    SubscriptionEntry sub;
    sub.name = QStringLiteral("Netflix");
    sub.amountText = QStringLiteral("15.49");
    sub.category = QStringLiteral("Subscriptions");
    sub.billingDayText = QStringLiteral("2");
    REQUIRE(s.controller.saveSubscription(sub, QDate(2026, 12, 3)));

    // The data really was written first, so the later zero counts mean something.
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM category_rules") == 1);
    REQUIRE(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 1);
    REQUIRE(rawInt(s.tmp.path(),
                   "SELECT COUNT(*) FROM app_settings WHERE key IN ('disabled_builtin_rules',"
                   "'rules_yours_collapsed','rules_builtin_collapsed')") == 3);

    QString error;
    REQUIRE_MESSAGE(s.controller.deleteAllData(&error), error.toStdString());
    CHECK(s.model.rules().isEmpty());
    CHECK(s.model.disabledBuiltInRules().isEmpty());
    CHECK_FALSE(s.model.yourRulesCollapsed());
    CHECK_FALSE(s.model.builtInRulesCollapsed());
    CHECK(s.model.subscriptions().isEmpty());

    s.closeStore();
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM category_rules") == 0);
    CHECK(rawInt(s.tmp.path(), "SELECT COUNT(*) FROM subscriptions") == 0);
    CHECK(rawInt(s.tmp.path(),
                 "SELECT COUNT(*) FROM app_settings WHERE key IN ('disabled_builtin_rules',"
                 "'rules_yours_collapsed','rules_builtin_collapsed')") == 0);
    const BudgetModel reloaded = reopen(s.tmp.path());
    CHECK(reloaded.rules().isEmpty());
    CHECK(reloaded.disabledBuiltInRules().isEmpty());
    CHECK_FALSE(reloaded.yourRulesCollapsed());
    CHECK_FALSE(reloaded.builtInRulesCollapsed());
    CHECK(reloaded.subscriptions().isEmpty());
}

TEST_CASE("Delete all data: exporting an empty app writes only the CSV header row") {
    CoverageDeleteSession s;
    REQUIRE(s.controller.createBudget("Food", "100", QDate(2026, 12, 1), QDate(2026, 12, 31)));
    REQUIRE(s.controller.addExpense("10", QDate(2026, 12, 3), "Groceries", {}));
    QString error;
    REQUIRE_MESSAGE(s.controller.deleteAllData(&error), error.toStdString());

    const QString out = s.tmp.path(QStringLiteral("empty.csv"));
    REQUIRE(s.controller.exportCsv(out));

    QFile file(out);
    REQUIRE(file.open(QIODevice::ReadOnly));
    CHECK(QString::fromUtf8(file.readAll()) ==
          QStringLiteral("Type,Category,Amount (USD),Expense date,Budget start,Budget end,Tags\r\n"));
}
