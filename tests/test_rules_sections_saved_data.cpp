// Rules page folds in saved data (feature RULESUI): the "Your rules" and "Built-in rules"
// folds are kept in app_settings as rules_yours_collapsed and rules_builtin_collapsed with the
// value 1, and the row is gone when the section is unfolded. A file with no keys, or with any
// other value, shows both sections unfolded and still loads whole.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "CategoryRules.h"
#include "persistence_test_support.h"

#include <memory>

using namespace persistence_test;

namespace {
const QString kYoursKey = QStringLiteral("rules_yours_collapsed");
const QString kBuiltInKey = QStringLiteral("rules_builtin_collapsed");

// The app's wiring order: store, display, then loadSaved().
struct App {
    TempDir tmp;
    std::unique_ptr<BudgetStore> store;
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    void open() {
        store = std::make_unique<BudgetStore>(tmp.path());
        controller.setStore(store.get());
        controller.setDisplay(&display);
        REQUIRE(controller.loadSaved());
    }
    // Releases the file so a second store (or raw SQL) can use it.
    void close() {
        controller.setStore(nullptr);
        store.reset();
    }
};

QString settingSql(const QString &key) {
    return QStringLiteral("SELECT value FROM app_settings WHERE key = '%1'").arg(key);
}

QVector<QVariantList> setting(const QString &path, const QString &key) {
    return rawRows(path, settingSql(key));
}

const QString kRuleRows =
    QStringLiteral("SELECT position, match_text, category FROM category_rules ORDER BY position");
const QString kDisabledRow =
    QStringLiteral("SELECT value FROM app_settings WHERE key = 'disabled_builtin_rules'");

// A file the app saved with two rules and one built-in turned off, and no fold.
void writeFileWithRules(const QString &path) {
    BudgetStore store(path);
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(model.addRule({"zorbo", "Dining out"}));
    REQUIRE(model.addRule({"quibble", "Transport"}));
    REQUIRE(model.setBuiltInRuleEnabled("Spotify", false));
    REQUIRE(store.save(model));
}

void checkRulesIntact(const BudgetModel &model) {
    REQUIRE(model.rules().size() == 2);
    CHECK(model.rules().at(0).matchText == QStringLiteral("zorbo"));
    CHECK(model.rules().at(0).category == QStringLiteral("Dining out"));
    CHECK(model.rules().at(1).matchText == QStringLiteral("quibble"));
    CHECK(model.rules().at(1).category == QStringLiteral("Transport"));
    CHECK(model.disabledBuiltInRules() == QStringList{"Spotify"});
}
}  // namespace

TEST_CASE("Saved rule folds: both folded sections are folded after reopening the file") {
    App app;
    app.open();
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    app.close();

    // A fresh store, model and controller on the same file, like restarting the app.
    BudgetStore store(app.tmp.path());
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setStore(&store);
    controller.setDisplay(&display);
    REQUIRE(controller.loadSaved());

    CHECK(model.yourRulesCollapsed());
    CHECK(model.builtInRulesCollapsed());
    const RulesScreen screen = controller.rulesScreen();
    CHECK(screen.userCollapsed);
    CHECK(screen.builtInCollapsed);
}

TEST_CASE("Saved rule folds: a folded section is saved as the value 1 and nothing else changes") {
    App app;
    app.open();
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, true));

    const QVector<QVariantList> yours = setting(app.tmp.path(), kYoursKey);
    REQUIRE(yours.size() == 1);
    CHECK(yours.at(0).at(0).toString() == QStringLiteral("1"));
    // The other section was not folded, so it has no row.
    CHECK(setting(app.tmp.path(), kBuiltInKey).isEmpty());
}

TEST_CASE("Saved rule folds: unfolding one section deletes its row and keeps the other's") {
    App app;
    app.open();
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    REQUIRE(setting(app.tmp.path(), kYoursKey).size() == 1);
    REQUIRE(setting(app.tmp.path(), kBuiltInKey).size() == 1);

    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, false));
    CHECK(setting(app.tmp.path(), kYoursKey).isEmpty());
    const QVector<QVariantList> builtIn = setting(app.tmp.path(), kBuiltInKey);
    REQUIRE(builtIn.size() == 1);
    CHECK(builtIn.at(0).at(0).toString() == QStringLiteral("1"));
    app.close();

    // After reopening: Your rules unfolded, Built-in rules still folded.
    const BudgetModel reloaded = reopen(app.tmp.path());
    CHECK_FALSE(reloaded.yourRulesCollapsed());
    CHECK(reloaded.builtInRulesCollapsed());

    // And the other way round.
    App second;
    second.open();
    REQUIRE(second.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    REQUIRE(second.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    REQUIRE(second.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, false));
    CHECK(setting(second.tmp.path(), kBuiltInKey).isEmpty());
    CHECK(setting(second.tmp.path(), kYoursKey).size() == 1);
    second.close();
    const BudgetModel secondReloaded = reopen(second.tmp.path());
    CHECK(secondReloaded.yourRulesCollapsed());
    CHECK_FALSE(secondReloaded.builtInRulesCollapsed());
}

TEST_CASE("Saved rule folds: a fold survives a later change that saves the whole file") {
    App app;
    app.open();
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    REQUIRE(app.controller.addRule("zorbo", "Dining out", false));
    REQUIRE(app.controller.setBuiltInRuleEnabled("Spotify", false));
    app.close();

    const BudgetModel reloaded = reopen(app.tmp.path());
    CHECK(reloaded.builtInRulesCollapsed());
    CHECK_FALSE(reloaded.yourRulesCollapsed());
    CHECK(reloaded.rules().size() == 1);
}

TEST_CASE("Saved rule folds: a file saved before the folds existed loads with both unfolded") {
    TempDir tmp;
    writeFileWithRules(tmp.path());
    // No fold keys were ever written.
    REQUIRE(setting(tmp.path(), kYoursKey).isEmpty());
    REQUIRE(setting(tmp.path(), kBuiltInKey).isEmpty());

    const BudgetModel loaded = reopen(tmp.path());
    CHECK_FALSE(loaded.yourRulesCollapsed());
    CHECK_FALSE(loaded.builtInRulesCollapsed());
    checkRulesIntact(loaded);
}

TEST_CASE("Saved rule folds: a bad saved value loads unfolded and the rest of the file loads") {
    for (const QString &bad : {QStringLiteral("yes"), QStringLiteral("2"), QStringLiteral("0"),
                               QStringLiteral("true"), QStringLiteral("")}) {
        CAPTURE(bad.toStdString());
        TempDir tmp;
        writeFileWithRules(tmp.path());
        REQUIRE(rawExec(tmp.path(),
                        {QStringLiteral("INSERT INTO app_settings VALUES('%1', '%2')")
                             .arg(kYoursKey, bad),
                         QStringLiteral("INSERT INTO app_settings VALUES('%1', '%2')")
                             .arg(kBuiltInKey, bad)}));

        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        CHECK_FALSE(model.yourRulesCollapsed());
        CHECK_FALSE(model.builtInRulesCollapsed());
        checkRulesIntact(model);
    }
}

TEST_CASE("Saved rule folds: one bad value does not undo the other section's good fold") {
    TempDir tmp;
    writeFileWithRules(tmp.path());
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT INTO app_settings VALUES('%1', 'maybe')").arg(kYoursKey),
                     QStringLiteral("INSERT INTO app_settings VALUES('%1', '1')").arg(kBuiltInKey)}));

    const BudgetModel loaded = reopen(tmp.path());
    CHECK_FALSE(loaded.yourRulesCollapsed());
    CHECK(loaded.builtInRulesCollapsed());
    checkRulesIntact(loaded);
}

TEST_CASE("Saved rule folds: the controller loads a file with a bad fold value and shows it unfolded") {
    App app;
    writeFileWithRules(app.tmp.path());
    REQUIRE(rawExec(app.tmp.path(),
                    {QStringLiteral("INSERT INTO app_settings VALUES('%1', '2')").arg(kYoursKey)}));
    app.open();  // REQUIRE(loadSaved()) inside

    const RulesScreen screen = app.controller.rulesScreen();
    CHECK_FALSE(screen.userCollapsed);
    CHECK_FALSE(screen.builtInCollapsed);
    CHECK(screen.userTotal == 2);
}

TEST_CASE("Saved rule folds: folding does not change the saved rules or the turned-off built-ins") {
    App app;
    writeFileWithRules(app.tmp.path());
    const QVector<QVariantList> rulesBefore = rawRows(app.tmp.path(), kRuleRows);
    const QVector<QVariantList> disabledBefore = rawRows(app.tmp.path(), kDisabledRow);
    REQUIRE(rulesBefore.size() == 2);
    REQUIRE(disabledBefore.size() == 1);

    app.open();
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    CHECK(rawRows(app.tmp.path(), kRuleRows) == rulesBefore);
    CHECK(rawRows(app.tmp.path(), kDisabledRow) == disabledBefore);

    REQUIRE(app.controller.setRulesSectionCollapsed(RulesSection::Yours, false));
    CHECK(rawRows(app.tmp.path(), kRuleRows) == rulesBefore);
    CHECK(rawRows(app.tmp.path(), kDisabledRow) == disabledBefore);
    app.close();

    checkRulesIntact(reopen(app.tmp.path()));
}
