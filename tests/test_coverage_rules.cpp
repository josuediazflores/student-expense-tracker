// Coverage for category rules: update, remove and reorder, and turning a built-in rule off and
// back on, are all written to the file and read back by a fresh app.
// Each case releases the first store before the same file is opened again.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "persistence_test_support.h"

#include <QDate>
#include <QString>

#include <memory>

using namespace persistence_test;

namespace {
struct CoverageRulesSession {
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    explicit CoverageRulesSession(const QString &path) : store(std::make_unique<BudgetStore>(path)) {
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved(QDate(2026, 12, 3)));
    }
};
}  // namespace

TEST_CASE("Category rules: an edited, moved and removed rule persist in order after the app restarts") {
    TempDir tmp;
    {
        CoverageRulesSession first(tmp.path());
        REQUIRE(first.controller.addRule("walmart", "Shopping", false));
        REQUIRE(first.controller.addRule("lyft", "Transport", false));
        REQUIRE(first.controller.addRule("tacos", "Dining out", false));
        REQUIRE(first.controller.updateRule(0, "trader joes", "Groceries"));
        REQUIRE(first.controller.removeRule(1));  // lyft
        REQUIRE(first.controller.moveRule(1, 0));  // tacos goes first
    }
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM category_rules") == 2);
    const BudgetModel reloaded = reopen(tmp.path());
    REQUIRE(reloaded.rules().size() == 2);
    CHECK(reloaded.rules().at(0).matchText == QStringLiteral("tacos"));
    CHECK(reloaded.rules().at(0).category == QStringLiteral("Dining out"));
    CHECK(reloaded.rules().at(1).matchText == QStringLiteral("trader joes"));
    CHECK(reloaded.rules().at(1).category == QStringLiteral("Groceries"));
}

TEST_CASE("Category rules: turning a built-in rule off persists, and turning it back on deletes the saved flag") {
    TempDir tmp;
    {
        CoverageRulesSession first(tmp.path());
        REQUIRE(first.controller.setBuiltInRuleEnabled("Target", false));
    }
    {
        const BudgetModel off = reopen(tmp.path());
        REQUIRE(off.disabledBuiltInRules().size() == 1);
        CHECK(off.disabledBuiltInRules().at(0).compare(QStringLiteral("Target"), Qt::CaseInsensitive) == 0);
        CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM app_settings WHERE key = 'disabled_builtin_rules'") == 1);
    }
    {
        CoverageRulesSession second(tmp.path());
        REQUIRE(second.model.disabledBuiltInRules().size() == 1);  // the first run's choice was loaded
        REQUIRE(second.controller.setBuiltInRuleEnabled("Target", true));
    }
    CHECK(reopen(tmp.path()).disabledBuiltInRules().isEmpty());
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM app_settings WHERE key = 'disabled_builtin_rules'") == 0);
}
