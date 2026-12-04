// Category rules: matching, built-ins, the expense sheet's autofill, the model's rules, the
// store round trip, and the controller's rule actions.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "BudgetStore.h"
#include "CategoryRules.h"
#include "persistence_test_support.h"

using namespace persistence_test;

namespace {
const QDate kDec2(2026, 12, 2);

CategoryRule rule(const QString &match, const QString &category) { return {match, category}; }

QString suggested(const QString &name, const QVector<CategoryRule> &user = {},
                  const QStringList &disabled = {}) {
    return suggestedCategory(name, user, disabled).value_or(QStringLiteral("<none>"));
}

int builtInIndex(const QString &matchText) {
    const auto &rules = builtInCategoryRules();
    for (int i = 0; i < rules.size(); ++i)
        if (rules.at(i).matchText == matchText) return i;
    return -1;
}

QStringList userMatches(const BudgetModel &model) {
    QStringList found;
    for (const CategoryRule &r : model.rules()) found.append(r.matchText);
    return found;
}
}  // namespace

TEST_CASE("Category rules: a name that contains the match text matches") {
    CHECK(ruleMatches("Walmart Purchase", "wal"));
    CHECK(ruleMatches("Walmart", "Walmart"));
    CHECK_FALSE(ruleMatches("Target", "Walmart"));
}

TEST_CASE("Category rules: matching ignores case") {
    CHECK(ruleMatches("WALMART #123", "walmart"));
    CHECK(ruleMatches("walmart", "WaLmArT"));
}

TEST_CASE("Category rules: extra and inner spaces are ignored") {
    CHECK(ruleMatches("Trader Joe's", "  trader   joe's "));
    CHECK(ruleMatches("  Trader    Joe's  Market ", "Trader Joe's"));
    CHECK(normalizedRuleText("  Trader   JOE's ") == QStringLiteral("trader joe's"));
}

TEST_CASE("Category rules: an empty name or empty match text never matches") {
    CHECK_FALSE(ruleMatches(QString(), "Walmart"));
    CHECK_FALSE(ruleMatches("Walmart", QString()));
    CHECK_FALSE(ruleMatches(QString(), QString()));
    CHECK_FALSE(ruleMatches("   ", "Walmart"));
    CHECK_FALSE(ruleMatches("Walmart", "   "));
}

TEST_CASE("Category rules: categoryFor returns the first matching rule in order") {
    const QVector<CategoryRule> rules{rule("wal", "Other"), rule("walmart", "Groceries")};
    CHECK(categoryFor("Walmart Purchase", rules) == std::optional<QString>("Other"));
    CHECK(categoryFor("Safeway", rules) == std::nullopt);
    CHECK(categoryFor("Walmart", {}) == std::nullopt);
}

TEST_CASE("Category rules: a user rule beats a built-in rule") {
    CHECK(suggested("Walmart Purchase") == QStringLiteral("Shopping"));
    CHECK(suggested("Walmart Purchase", {rule("walmart", "Other")}) == QStringLiteral("Other"));
}

TEST_CASE("Category rules: a disabled built-in rule is skipped, ignoring case") {
    CHECK(suggested("Walmart Purchase", {}, {"Walmart"}) == QStringLiteral("<none>"));
    CHECK(suggested("Walmart Purchase", {}, {"walmart"}) == QStringLiteral("<none>"));
    CHECK(suggested("Walmart Purchase", {}, {"WALMART"}) == QStringLiteral("<none>"));
    // Turning one off leaves the others on.
    CHECK(suggested("Safeway", {}, {"Walmart"}) == QStringLiteral("Groceries"));
}

TEST_CASE("Category rules: Uber Eats is Dining out and Uber is Transport") {
    CHECK(suggested("Uber Eats order") == QStringLiteral("Dining out"));
    CHECK(suggested("Uber ride") == QStringLiteral("Transport"));
    // With Uber Eats turned off, the later Uber rule catches it.
    CHECK(suggested("Uber Eats order", {}, {"Uber Eats"}) == QStringLiteral("Transport"));
}

TEST_CASE("Category rules: the built-in table, in order, and every category is allowed") {
    // The plan's table (docs/plans/more-categories.md), rule by rule, in its checking order.
    const QVector<CategoryRule> expected{
        {"Prime Day", "Shopping"},
        {"Amazon Prime", "Subscriptions"},  {"Prime Video", "Subscriptions"},
        {"Spotify", "Subscriptions"},       {"Netflix", "Subscriptions"},
        {"Hulu", "Subscriptions"},          {"Disney+", "Subscriptions"},
        {"YouTube Premium", "Subscriptions"}, {"Apple Music", "Subscriptions"},
        {"Apple.com/bill", "Subscriptions"},
        {"iCloud", "Subscriptions"},        {"ChatGPT", "Subscriptions"},
        {"HBO Max", "Subscriptions"},
        {"Uber Eats", "Dining out"},        {"Uber *Eats", "Dining out"},
        {"Uber* Eats", "Dining out"},       {"Uber*Eats", "Dining out"},
        {"UberEats", "Dining out"},         {"DoorDash", "Dining out"},
        {"Grubhub", "Dining out"},          {"Starbucks", "Dining out"},
        {"Philz", "Dining out"},            {"Chipotle", "Dining out"},
        {"McDonald's", "Dining out"},       {"Panda Express", "Dining out"},
        {"In-N-Out", "Dining out"},         {"Chick-fil-A", "Dining out"},
        {"Safeway", "Groceries"},           {"Trader Joe's", "Groceries"},
        {"Whole Foods", "Groceries"},       {"Costco", "Groceries"},
        {"Lucky", "Groceries"},             {"Smart & Final", "Groceries"},
        {"99 Ranch", "Groceries"},          {"Sprouts", "Groceries"},
        {"Grocery Outlet", "Groceries"},
        // Benson, SCU Dining, Cellar Market and the other SCU dining places are Dining points
        // rules; they are checked in test_dining_venue_rules.cpp and left out of this table.
        {"Uber", "Transport"},              {"Lyft", "Transport"},
        {"Shell", "Transport"},             {"Chevron", "Transport"},
        {"Caltrain", "Transport"},          {"VTA", "Transport"},
        {"Clipper", "Transport"},           {"BART", "Transport"},
        {"Arco", "Transport"},              {"Parking", "Transport"},
        {"Airbnb", "Travel"},               {"Amtrak", "Travel"},
        {"Expedia", "Travel"},              {"Airlines", "Travel"},
        {"Flight", "Travel"},               {"Hotel", "Travel"},
        {"Greyhound", "Travel"},            {"FlixBus", "Travel"},
        {"SJC", "Travel"},                  {"SFO", "Travel"},
        {"Bookstore", "School supplies"},   {"Staples", "School supplies"},
        {"Office Depot", "School supplies"}, {"Chegg", "School supplies"},
        {"Pearson", "School supplies"},
        {"Walmart", "Shopping"},            {"Target", "Shopping"},
        {"Amazon", "Shopping"},             {"Apple Store", "Shopping"},
        {"Best Buy", "Shopping"},
        {"IKEA", "Shopping"},               {"Uniqlo", "Shopping"},
        {"Valley Fair", "Shopping"},
        {"Rent-A-Car", "Travel"},           {"Rent the Runway", "Shopping"},
        {"Rent A Car", "Travel"},           {"Rent-A-Center", "Shopping"},
        {"Rent", "Rent & utilities"},       {"PG&E", "Rent & utilities"},
        {"Silicon Valley Power", "Rent & utilities"}, {"Comcast", "Rent & utilities"},
        {"Xfinity", "Rent & utilities"},    {"AT&T", "Rent & utilities"},
        {"T-Mobile", "Rent & utilities"},   {"Verizon", "Rent & utilities"},
        {"AMC", "Entertainment"},           {"Cinemark", "Entertainment"},
        {"Ticketmaster", "Entertainment"},  {"Eventbrite", "Entertainment"},
        {"Great America", "Entertainment"}, {"Steam", "Entertainment"},
        {"PlayStation", "Entertainment"},   {"Nintendo", "Entertainment"},
        {"Xbox", "Entertainment"},
        {"CVS", "Health & wellness"},       {"Walgreens", "Health & wellness"},
        {"Cowell", "Health & wellness"},    {"Pharmacy", "Health & wellness"},
        {"Planet Fitness", "Health & wellness"}, {"Great Clips", "Health & wellness"},
        {"Supercuts", "Health & wellness"}, {"Ulta", "Health & wellness"},
        {"Sephora", "Health & wellness"},
    };
    QVector<CategoryRule> built;  // every built-in except the Dining points ones, in order
    for (const CategoryRule &r : builtInCategoryRules())
        if (r.category != QStringLiteral("Dining points")) built.append(r);
    REQUIRE(built.size() == expected.size());
    for (int i = 0; i < expected.size(); ++i) {
        INFO("rule " << i << ": " << expected.at(i).matchText.toStdString());
        CHECK(built.at(i).matchText == expected.at(i).matchText);
        CHECK(built.at(i).category == expected.at(i).category);
    }
    CHECK(builtInIndex("Uber Eats") < builtInIndex("Uber"));
    CHECK(builtInIndex("Uber *Eats") < builtInIndex("Uber"));
    CHECK(builtInIndex("Uber* Eats") < builtInIndex("Uber"));
    CHECK(builtInIndex("Uber*Eats") < builtInIndex("Uber"));
    CHECK(builtInIndex("UberEats") < builtInIndex("Uber"));
    CHECK(builtInIndex("Amazon Prime") < builtInIndex("Amazon"));
    CHECK(builtInIndex("Starbucks") < builtInIndex("Target"));
    for (const CategoryRule &r : builtInCategoryRules()) CHECK(ruleCategories().contains(r.category));
    for (const char *text : {"Benson", "SCU Dining", "Cellar Market"}) {
        INFO(text);
        REQUIRE(builtInIndex(text) >= 0);
        CHECK(builtInCategoryRules().at(builtInIndex(text)).category == QStringLiteral("Dining points"));
    }
}

TEST_CASE("Category rules: the categories a rule may name, in picker order") {
    const QStringList expected{"Dining points",   "Groceries",     "Dining out",
                               "Rent & utilities", "Transport",    "Travel",
                               "School supplies", "Shopping",      "Subscriptions",
                               "Entertainment",   "Health & wellness", "Other"};
    CHECK(ruleCategories() == expected);
}

TEST_CASE("Category rules: autofill fills the category from a suggestion") {
    CategoryAutofill autofill;
    autofill.reset("Other");
    CHECK(autofill.nameChanged(std::optional<QString>("Groceries")) == QStringLiteral("Groceries"));
    CHECK(autofill.category() == QStringLiteral("Groceries"));
    CHECK_FALSE(autofill.pickedByHand());
    // A later suggestion replaces an earlier one while nothing was picked by hand.
    CHECK(autofill.nameChanged(std::optional<QString>("Transport")) == QStringLiteral("Transport"));
}

TEST_CASE("Category rules: autofill restores the starting category when the match goes away") {
    CategoryAutofill autofill;
    autofill.reset("Other");
    autofill.nameChanged(std::optional<QString>("Groceries"));
    CHECK(autofill.nameChanged(std::nullopt) == QStringLiteral("Other"));
    CHECK(autofill.category() == QStringLiteral("Other"));
}

TEST_CASE("Category rules: autofill never overwrites a category picked by hand") {
    CategoryAutofill autofill;
    autofill.reset("Other");
    autofill.pick("Transport");
    CHECK(autofill.pickedByHand());
    CHECK(autofill.nameChanged(std::optional<QString>("Groceries")) == QStringLiteral("Transport"));
    CHECK(autofill.nameChanged(std::nullopt) == QStringLiteral("Transport"));
    CHECK(autofill.category() == QStringLiteral("Transport"));
}

TEST_CASE("Category rules: a hand pick after a suggestion also wins") {
    CategoryAutofill autofill;
    autofill.reset("Other");
    autofill.nameChanged(std::optional<QString>("Groceries"));
    autofill.pick("Dining points");
    CHECK(autofill.nameChanged(std::optional<QString>("Dining out")) == QStringLiteral("Dining points"));
}

TEST_CASE("Category rules: resetting autofill clears the hand pick") {
    CategoryAutofill autofill;
    autofill.reset("Other");
    autofill.pick("Transport");
    autofill.reset("Dining points");
    CHECK_FALSE(autofill.pickedByHand());
    CHECK(autofill.category() == QStringLiteral("Dining points"));
    CHECK(autofill.nameChanged(std::optional<QString>("Groceries")) == QStringLiteral("Groceries"));
    CHECK(autofill.nameChanged(std::nullopt) == QStringLiteral("Dining points"));
}

TEST_CASE("Category rules: the model adds, updates, moves, and removes rules in order") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addRule(rule("walmart", "Groceries"), &error));
    REQUIRE(model.addRule(rule("lyft", "Transport"), &error));
    REQUIRE(model.addRule(rule("boba", "Dining out"), &error));
    CHECK(userMatches(model) == QStringList{"walmart", "lyft", "boba"});

    REQUIRE(model.updateRule(1, rule("bart", "Transport"), &error));
    CHECK(userMatches(model) == QStringList{"walmart", "bart", "boba"});

    REQUIRE(model.moveRule(2, 0, &error));
    CHECK(userMatches(model) == QStringList{"boba", "walmart", "bart"});
    REQUIRE(model.moveRule(0, 2, &error));
    CHECK(userMatches(model) == QStringList{"walmart", "bart", "boba"});

    REQUIRE(model.removeRule(1, &error));
    CHECK(userMatches(model) == QStringList{"walmart", "boba"});
}

TEST_CASE("Category rules: the model rejects a match text shorter than 2 after trimming") {
    BudgetModel model;
    QString error;
    CHECK_FALSE(model.addRule(rule("a", "Other"), &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.addRule(rule(" a ", "Other"), &error));
    CHECK_FALSE(error.isEmpty());
    CHECK_FALSE(model.addRule(rule("", "Other")));
    CHECK_FALSE(model.addRule(rule("   ", "Other")));
    CHECK(model.rules().isEmpty());
    CHECK(model.addRule(rule(" ab ", "Other")));
}

TEST_CASE("Category rules: the model rejects an unknown category and fixes category case") {
    BudgetModel model;
    QString error;
    CHECK_FALSE(model.addRule(rule("walmart", "Textbooks"), &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.rules().isEmpty());

    REQUIRE(model.addRule(rule("walmart", "groceries"), &error));
    CHECK(model.rules().at(0).category == QStringLiteral("Groceries"));
    REQUIRE(model.addRule(rule("lyft", "TRANSPORT"), &error));
    CHECK(model.rules().at(1).category == QStringLiteral("Transport"));
    REQUIRE(model.updateRule(0, rule("walmart", "school SUPPLIES"), &error));
    CHECK(model.rules().at(0).category == QStringLiteral("School supplies"));
    CHECK_FALSE(model.updateRule(0, rule("walmart", "Textbooks"), &error));
    CHECK(model.rules().at(0).category == QStringLiteral("School supplies"));
}

TEST_CASE("Category rules: the model rejects a duplicate match text ignoring case and spaces") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addRule(rule("Trader Joe's", "Groceries"), &error));
    CHECK_FALSE(model.addRule(rule("trader   joe's", "Other"), &error));
    CHECK_FALSE(error.isEmpty());
    CHECK_FALSE(model.addRule(rule("  TRADER JOE'S ", "Other")));
    CHECK(model.rules().size() == 1);

    REQUIRE(model.addRule(rule("lyft", "Transport"), &error));
    // Another rule may not take an existing rule's text, but a rule may keep its own.
    CHECK_FALSE(model.updateRule(1, rule("TRADER joe's", "Transport"), &error));
    CHECK(model.updateRule(0, rule("trader joe's", "Other"), &error));
}

TEST_CASE("Category rules: the model stores the match text trimmed and collapsed") {
    BudgetModel model;
    REQUIRE(model.addRule(rule("  Panda    Express ", "Dining out")));
    CHECK(model.rules().at(0).matchText == QStringLiteral("Panda Express"));
    REQUIRE(model.updateRule(0, rule("  Whole   Foods  ", "Groceries")));
    CHECK(model.rules().at(0).matchText == QStringLiteral("Whole Foods"));
}

TEST_CASE("Category rules: the model reports an out-of-range index") {
    BudgetModel model;
    QString error;
    REQUIRE(model.addRule(rule("walmart", "Groceries")));

    CHECK_FALSE(model.updateRule(1, rule("lyft", "Transport"), &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.updateRule(-1, rule("lyft", "Transport"), &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.removeRule(1, &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.removeRule(-1, &error));
    error.clear();
    CHECK_FALSE(model.moveRule(0, 1, &error));
    CHECK_FALSE(error.isEmpty());
    error.clear();
    CHECK_FALSE(model.moveRule(5, 0, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(userMatches(model) == QStringList{"walmart"});
}

TEST_CASE("Category rules: the model turns a built-in rule off and on") {
    BudgetModel model;
    QString error;
    CHECK(model.disabledBuiltInRules().isEmpty());
    REQUIRE(model.setBuiltInRuleEnabled("Walmart", false, &error));
    CHECK(model.disabledBuiltInRules() == QStringList{"Walmart"});
    REQUIRE(model.setBuiltInRuleEnabled("Walmart", true, &error));
    CHECK(model.disabledBuiltInRules().isEmpty());
}

TEST_CASE("Category rules: the model rejects a built-in rule that does not exist") {
    BudgetModel model;
    QString error;
    CHECK_FALSE(model.setBuiltInRuleEnabled("Nonexistent Store", false, &error));
    CHECK_FALSE(error.isEmpty());
    CHECK(model.disabledBuiltInRules().isEmpty());
}

TEST_CASE("Category rules: rules and turned-off built-ins survive saving and reloading") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addRule(rule("walmart", "Other")));
        REQUIRE(model.addRule(rule("Boba   Guys", "Dining out")));
        REQUIRE(model.addRule(rule("lyft", "Dining points")));
        REQUIRE(model.moveRule(2, 0));
        REQUIRE(model.setBuiltInRuleEnabled("Target", false));
        REQUIRE(model.setBuiltInRuleEnabled("Uber Eats", false));
        REQUIRE(store.save(model));
    }
    BudgetStore store(tmp.path());
    BudgetModel model;
    REQUIRE(store.load(model));
    REQUIRE(model.rules().size() == 3);
    CHECK(model.rules().at(0).matchText == QStringLiteral("lyft"));
    CHECK(model.rules().at(0).category == QStringLiteral("Dining points"));
    CHECK(model.rules().at(1).matchText == QStringLiteral("walmart"));
    CHECK(model.rules().at(1).category == QStringLiteral("Other"));
    CHECK(model.rules().at(2).matchText == QStringLiteral("Boba Guys"));
    CHECK(model.disabledBuiltInRules().size() == 2);
    CHECK(model.disabledBuiltInRules().contains("Target"));
    CHECK(model.disabledBuiltInRules().contains("Uber Eats"));
}

TEST_CASE("Category rules: a saved file whose rule names an unknown category fails to load") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addRule(rule("walmart", "Groceries")));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("UPDATE category_rules SET category = 'Textbooks'"
                                                " WHERE position = 0")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK_FALSE(error.isEmpty());
    // The bad file is left as it was.
    CHECK(rawInt(tmp.path(), "SELECT COUNT(*) FROM category_rules WHERE category = 'Textbooks'") == 1);
}

TEST_CASE("Category rules: a saved rule with an unknown category inserted by hand fails to load") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.addRule(rule("walmart", "Groceries")));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(), {QStringLiteral("INSERT INTO category_rules VALUES"
                                                "(1, 'target', 'Textbooks')")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("Category rules: a disabled-rules setting that is not a JSON list fails to load") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.setBuiltInRuleEnabled("Target", false));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                    "('disabled_builtin_rules', '{\"Target\": true}')")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("Category rules: a disabled-rules setting that is not JSON at all fails to load") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                    "('disabled_builtin_rules', 'Target, Lucky')")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    CHECK_FALSE(store.load(model, &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("Category rules: the controller suggests a category for a typed name") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    CHECK(controller.suggestCategory("Walmart #123") == QStringLiteral("Shopping"));
    CHECK(controller.suggestCategory("Uber Eats order") == QStringLiteral("Dining out"));
    CHECK(controller.suggestCategory("Piano lesson").isEmpty());
    CHECK(controller.suggestCategory(QString()).isEmpty());
    CHECK(controller.suggestCategory("   ").isEmpty());
}

TEST_CASE("Category rules: the controller's suggestion follows the student's rules") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    REQUIRE(controller.addRule("walmart", "Other", false));
    CHECK(controller.suggestCategory("Walmart #123") == QStringLiteral("Other"));
    REQUIRE(controller.setBuiltInRuleEnabled("Target", false));
    CHECK(controller.suggestCategory("Target run").isEmpty());
}

TEST_CASE("Category rules: the rules screen lists the student's rules then the built-in rules") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.addRule("boba", "Dining out", false));
    REQUIRE(controller.addRule("bart", "Transport", false));
    REQUIRE(controller.setBuiltInRuleEnabled("Costco", false));

    const RulesScreen screen = controller.rulesScreen();
    REQUIRE(screen.userRules.size() == 2);
    CHECK(screen.userRules.at(0).matchText == QStringLiteral("boba"));
    CHECK(screen.userRules.at(0).category == QStringLiteral("Dining out"));
    CHECK_FALSE(screen.userRules.at(0).builtIn);
    CHECK(screen.userRules.at(0).enabled);
    CHECK(screen.userRules.at(1).matchText == QStringLiteral("bart"));

    REQUIRE(screen.builtInRules.size() == builtInCategoryRules().size());
    for (int i = 0; i < screen.builtInRules.size(); ++i) {
        const RuleRow &row = screen.builtInRules.at(i);
        CHECK(row.builtIn);
        CHECK(row.matchText == builtInCategoryRules().at(i).matchText);
        CHECK(row.category == builtInCategoryRules().at(i).category);
        CHECK(row.enabled == (row.matchText != QStringLiteral("Costco")));
    }
    CHECK(screen.categories == ruleCategories());
}

TEST_CASE("Category rules: adding a rule and changing existing expenses recategorizes matches only") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Groceries", {"weekly"}, "Walmart #1", "with Sam"));
    REQUIRE(model.addExpense("6", kDec2, "Other", {}, "WALMART #2", QString()));
    REQUIRE(model.addExpense("7", kDec2, "Groceries", {}, "Target", QString()));
    REQUIRE(model.addExpense("8", kDec2, "Groceries", {}, QString(), QString()));

    REQUIRE(controller.addRule("walmart", "Transport", true));

    REQUIRE(model.rules().size() == 1);
    CHECK(model.expenses().at(0).category == QStringLiteral("Transport"));
    CHECK(model.expenses().at(1).category == QStringLiteral("Transport"));
    CHECK(model.expenses().at(2).category == QStringLiteral("Groceries"));
    CHECK(model.expenses().at(3).category == QStringLiteral("Groceries"));
    // Only the category moved.
    CHECK(model.expenses().at(0).tags == QStringList{"weekly"});
    CHECK(model.expenses().at(0).name == QStringLiteral("Walmart #1"));
    CHECK(model.expenses().at(0).note == QStringLiteral("with Sam"));
    CHECK(model.expenses().at(0).amountCents.toString() == QStringLiteral("500"));
}

TEST_CASE("Category rules: adding a rule without the change-existing choice changes no expense") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Groceries", {}, "Walmart #1", QString()));
    REQUIRE(model.addExpense("6", kDec2, "Other", {}, "Walmart #2", QString()));

    REQUIRE(controller.addRule("walmart", "Transport", false));

    CHECK(model.rules().size() == 1);
    CHECK(model.expenses().at(0).category == QStringLiteral("Groceries"));
    CHECK(model.expenses().at(1).category == QStringLiteral("Other"));
}

TEST_CASE("Category rules: a rejected rule changes no expense even with change-existing") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Groceries", {}, "Walmart", QString()));

    CHECK_FALSE(controller.addRule("w", "Transport", true));
    CHECK(model.rules().isEmpty());
    CHECK(model.expenses().at(0).category == QStringLiteral("Groceries"));
}

TEST_CASE("Category rules: previewing a rule counts matches and the ones that would change") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", QDate(2026, 12, 1), "Groceries", {}, "Walmart #1", QString()));
    REQUIRE(model.addExpense("6", QDate(2026, 12, 2), "Other", {}, "walmart #2", QString()));
    REQUIRE(model.addExpense("7", QDate(2026, 12, 2), "Groceries", {}, "Target", QString()));
    REQUIRE(model.addExpense("8", QDate(2026, 12, 2), "Other", {}, QString(), QString()));

    const RulePreview preview = controller.previewRule("walmart", "Other");
    CHECK(preview.error.isEmpty());
    CHECK(preview.matchCount == 2);
    CHECK(preview.changeCount == 1);
    REQUIRE(preview.matches.size() == 2);
    // Newest first.
    CHECK(preview.matches.at(0).dateValue == QDate(2026, 12, 2));
    CHECK(preview.matches.at(1).dateValue == QDate(2026, 12, 1));
    // Previewing saves nothing.
    CHECK(model.rules().isEmpty());
    CHECK(model.expenses().at(0).category == QStringLiteral("Groceries"));
}

TEST_CASE("Category rules: previewing a one-character match returns an error") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Groceries", {}, "Walmart", QString()));

    const RulePreview preview = controller.previewRule("a", "Other");
    CHECK_FALSE(preview.error.isEmpty());
    CHECK(preview.matchCount == 0);
    CHECK(preview.changeCount == 0);
}

TEST_CASE("Category rules: the controller updates, moves, and removes the student's rules") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(controller.addRule("boba", "Dining out", false));
    REQUIRE(controller.addRule("bart", "Transport", false));
    REQUIRE(controller.addRule("lyft", "Transport", false));

    REQUIRE(controller.updateRule(0, "boba guys", "Dining out"));
    REQUIRE(controller.moveRule(2, 0));
    CHECK(userMatches(model) == QStringList{"lyft", "boba guys", "bart"});
    REQUIRE(controller.removeRule(1));
    CHECK(userMatches(model) == QStringList{"lyft", "bart"});
    CHECK_FALSE(controller.removeRule(9));
    CHECK_FALSE(controller.updateRule(9, "zzz", "Other"));
}

TEST_CASE("Category rules: the controller refuses an unknown built-in rule") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    CHECK_FALSE(controller.setBuiltInRuleEnabled("Nonexistent Store", false));
    CHECK(model.disabledBuiltInRules().isEmpty());
}

TEST_CASE("Category rules: a named expense with no rule of the student's offers one") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Other", {}, "Walmart", QString()));

    // A built-in rule matches the name, but only the student's own rules count.
    CHECK(controller.offersRuleFor(0));
    // A rule of the student's that does not match the name does not count either.
    REQUIRE(model.addRule(rule("lyft", "Transport")));
    CHECK(controller.offersRuleFor(0));
}

TEST_CASE("Category rules: an unnamed expense offers no rule") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Other", {}, QString(), QString()));

    CHECK_FALSE(controller.offersRuleFor(0));
    CHECK_FALSE(controller.offersRuleFor(7));
    CHECK_FALSE(controller.offersRuleFor(-1));
}

TEST_CASE("Category rules: an expense matched by one of the student's rules offers no rule") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Other", {}, "Walmart Supercenter", QString()));
    REQUIRE(model.addRule(rule("walmart", "Groceries")));

    CHECK_FALSE(controller.offersRuleFor(0));
}

TEST_CASE("Category rules: a one-letter name offers no rule, since Always could not save it") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);
    REQUIRE(model.addExpense("5", kDec2, "Other", {}, "A", QString()));

    CHECK_FALSE(controller.offersRuleFor(0));
    CHECK_FALSE(controller.addRule("A", "Groceries", false));
}

TEST_CASE("Category rules: a turned-off built-in rule that no longer exists is skipped on load") {
    TempDir tmp;
    {
        BudgetStore store(tmp.path());
        BudgetModel model;
        REQUIRE(store.load(model));
        REQUIRE(model.setBuiltInRuleEnabled("Target", false));
        REQUIRE(store.save(model));
    }
    REQUIRE(rawExec(tmp.path(),
                    {QStringLiteral("INSERT OR REPLACE INTO app_settings(key, value) VALUES"
                                    "('disabled_builtin_rules', '[\"Target\", \"Old Store\"]')")}));
    BudgetStore store(tmp.path());
    BudgetModel model;
    QString error;
    REQUIRE(store.load(model, &error));
    CHECK(model.disabledBuiltInRules() == QStringList{"Target"});
    CHECK(store.save(model, &error));
}

TEST_CASE("Category rules: previewing a rule that already exists or is too long returns an error") {
    BudgetModel model;
    BudgetController controller(model);
    REQUIRE(model.addRule(rule("Walmart", "Groceries")));

    CHECK_FALSE(controller.previewRule("  walmart ", "Other").error.isEmpty());
    CHECK_FALSE(controller.previewRule(QString(61, QLatin1Char('x')), "Other").error.isEmpty());
    CHECK(controller.previewRule("Target", "Other").error.isEmpty());
}
