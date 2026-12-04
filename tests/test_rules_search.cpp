// Rules page search and foldable sections (feature RULESUI): the search test, the count text,
// the rule for when a section shows its rows, what the controller puts on the Rules screen for
// a search, and the fold setter. The fold's saved form is in test_rules_sections_saved_data.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "CategoryRules.h"
#include "persistence_test_support.h"

using namespace persistence_test;

namespace {
// Merchant words no built-in rule uses, so only the student's own rules can match them.
struct Fixture {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;

    Fixture() {
        controller.setDisplay(&display);
        REQUIRE(controller.addRule("zorbo", "Dining out", false));     // row 0
        REQUIRE(controller.addRule("quibble", "Transport", false));    // row 1
        REQUIRE(controller.addRule("flarn", "Dining out", false));     // row 2
    }
};

QStringList matchTexts(const QVector<RuleRow> &rows) {
    QStringList found;
    for (const RuleRow &row : rows) found.append(row.matchText);
    return found;
}

int builtInCountMatching(const QString &needle) {
    int count = 0;
    for (const CategoryRule &r : builtInCategoryRules())
        if (r.matchText.contains(needle, Qt::CaseInsensitive) ||
            r.category.contains(needle, Qt::CaseInsensitive))
            ++count;
    return count;
}
}  // namespace

TEST_CASE("Rules search: a word in the rule's match text is found, ignoring case") {
    CHECK(ruleMatchesSearch("Walmart", "Shopping", "wal"));
    CHECK(ruleMatchesSearch("Walmart", "Shopping", "WALMART"));
    CHECK(ruleMatchesSearch("walmart", "Shopping", "MaRt"));
    CHECK_FALSE(ruleMatchesSearch("Walmart", "Shopping", "target"));
}

TEST_CASE("Rules search: a search that matches only the category finds the rule") {
    // "zorbo" does not contain "dining", but its category Dining out does.
    CHECK(ruleMatchesSearch("zorbo", "Dining out", "dining"));
    CHECK(ruleMatchesSearch("zorbo", "Dining out", "DINING OUT"));
    CHECK_FALSE(ruleMatchesSearch("zorbo", "Transport", "dining"));
}

TEST_CASE("Rules search: a blank or all-space search matches every rule") {
    CHECK(ruleMatchesSearch("zorbo", "Dining out", QString()));
    CHECK(ruleMatchesSearch("zorbo", "Dining out", QStringLiteral("")));
    CHECK(ruleMatchesSearch("zorbo", "Dining out", QStringLiteral("   ")));
    CHECK(ruleMatchesSearch("zorbo", "Dining out", QStringLiteral(" \t ")));
    CHECK(ruleMatchesSearch("Disney+", "Subscriptions", QStringLiteral("  ")));
}

TEST_CASE("Rules search: spaces around and inside the search are collapsed") {
    CHECK(ruleMatchesSearch("Trader Joe", "Groceries", "trader   joe"));
    CHECK(ruleMatchesSearch("Trader Joe", "Groceries", "   trader joe   "));
    CHECK(ruleMatchesSearch("Trader Joe", "Groceries", "  TRADER    JOE "));
    CHECK(ruleMatchesSearch("zorbo", "Dining out", "dining    out"));
    CHECK_FALSE(ruleMatchesSearch("Trader Joe", "Groceries", "traderjoe"));
}

TEST_CASE("Rules search: symbols are plain text, not a pattern") {
    // The categories here have none of the symbols, so only the match text can answer.
    CHECK(ruleMatchesSearch("AT&T", "Shopping", "AT&T"));
    CHECK(ruleMatchesSearch("AT&T", "Shopping", "&"));
    CHECK_FALSE(ruleMatchesSearch("ATT", "Shopping", "AT&T"));
    CHECK_FALSE(ruleMatchesSearch("Netflix", "Shopping", "&"));

    CHECK(ruleMatchesSearch("Disney+", "Subscriptions", "+"));
    CHECK(ruleMatchesSearch("Disney+", "Subscriptions", "ney+"));
    CHECK_FALSE(ruleMatchesSearch("Netflix", "Subscriptions", "+"));
    CHECK_FALSE(ruleMatchesSearch("Disney", "Subscriptions", "y+"));

    CHECK(ruleMatchesSearch("Cafe (Main St)", "Shopping", "("));
    CHECK(ruleMatchesSearch("Cafe (Main St)", "Shopping", "(main"));
    CHECK_FALSE(ruleMatchesSearch("Cafe Main St", "Shopping", "("));

    // A dot is not "any letter", and a star is not a wildcard.
    CHECK(ruleMatchesSearch("a.b", "Shopping", "."));
    CHECK_FALSE(ruleMatchesSearch("abc", "Shopping", "."));
    CHECK_FALSE(ruleMatchesSearch("abc", "Shopping", "a*c"));
    CHECK_FALSE(ruleMatchesSearch("abc", "Shopping", "^a"));
}

TEST_CASE("Rules search: a word in neither the rule nor its category does not match") {
    CHECK_FALSE(ruleMatchesSearch("zorbo", "Dining out", "xyz"));
    CHECK_FALSE(ruleMatchesSearch("zorbo", "Dining out", "zorbos"));
    CHECK_FALSE(ruleMatchesSearch("zorbo", "Dining out", "dining in"));
}

TEST_CASE("Rules count text: the total, 'n of total' while searching, and 0 when there are no rules") {
    CHECK(rulesCountText(104, 104, false) == QStringLiteral("104"));
    CHECK(rulesCountText(2, 2, false) == QStringLiteral("2"));
    CHECK(rulesCountText(3, 104, true) == QStringLiteral("3 of 104"));
    CHECK(rulesCountText(0, 104, true) == QStringLiteral("0 of 104"));
    CHECK(rulesCountText(104, 104, true) == QStringLiteral("104 of 104"));
    CHECK(rulesCountText(0, 0, false) == QStringLiteral("0"));
    CHECK(rulesCountText(0, 0, true) == QStringLiteral("0"));
}

TEST_CASE("Rules section open: a section is never open once closed during this search") {
    for (const bool saved : {false, true})
        for (const bool searching : {false, true})
            for (const int matches : {0, 3}) {
                CAPTURE(saved);
                CAPTURE(searching);
                CAPTURE(matches);
                CHECK_FALSE(rulesSectionOpen(saved, searching, matches, true));
            }
}

TEST_CASE("Rules section open: an unfolded section is open, with or without a search") {
    CHECK(rulesSectionOpen(false, false, 5, false));
    CHECK(rulesSectionOpen(false, false, 0, false));
    CHECK(rulesSectionOpen(false, true, 5, false));
    CHECK(rulesSectionOpen(false, true, 0, false));
}

TEST_CASE("Rules section open: a folded section opens only while a search finds rows in it") {
    CHECK_FALSE(rulesSectionOpen(true, false, 5, false));  // folded, nothing typed
    CHECK_FALSE(rulesSectionOpen(true, false, 0, false));
    CHECK(rulesSectionOpen(true, true, 1, false));         // folded, search found rows
    CHECK(rulesSectionOpen(true, true, 5, false));
    CHECK_FALSE(rulesSectionOpen(true, true, 0, false));   // folded, search found none
}

TEST_CASE("Rules screen: with no search every rule is listed with its row number and the totals are the sizes") {
    Fixture f;
    const RulesScreen screen = f.controller.rulesScreen();

    REQUIRE(screen.userRules.size() == 3);
    CHECK(matchTexts(screen.userRules) == QStringList{"zorbo", "quibble", "flarn"});
    for (int i = 0; i < screen.userRules.size(); ++i) {
        INFO("rule " << i);
        CHECK(screen.userRules.at(i).row == i);
        CHECK_FALSE(screen.userRules.at(i).builtIn);
    }
    CHECK(screen.builtInRules.size() == builtInCategoryRules().size());
    for (const RuleRow &row : screen.builtInRules) {
        CHECK(row.builtIn);
        CHECK(row.row == -1);
    }
    CHECK(screen.userTotal == 3);
    CHECK(screen.builtInTotal == builtInCategoryRules().size());
    CHECK(screen.search.isEmpty());
    CHECK_FALSE(screen.userCollapsed);
    CHECK_FALSE(screen.builtInCollapsed);

    // A blank search is no search.
    const RulesScreen blank = f.controller.rulesScreen(QStringLiteral("   "));
    CHECK(blank.userRules.size() == 3);
    CHECK(blank.builtInRules.size() == builtInCategoryRules().size());
    CHECK(blank.search.isEmpty());
}

TEST_CASE("Rules screen: a search keeps only the matching rules and leaves the totals alone") {
    Fixture f;
    const RulesScreen screen = f.controller.rulesScreen(QStringLiteral("QUIBB"));

    REQUIRE(screen.userRules.size() == 1);
    CHECK(screen.userRules.at(0).matchText == QStringLiteral("quibble"));
    CHECK(screen.userTotal == 3);
    CHECK(screen.builtInTotal == builtInCategoryRules().size());
    // No built-in rule has "quibb" in its word or category.
    CHECK(screen.builtInRules.isEmpty());
}

TEST_CASE("Rules screen: rules that match only by category are kept, in their order") {
    Fixture f;
    const RulesScreen screen = f.controller.rulesScreen(QStringLiteral("dining"));

    CHECK(matchTexts(screen.userRules) == QStringList{"zorbo", "flarn"});
    CHECK(screen.userTotal == 3);
}

TEST_CASE("Rules screen: a rule keeps its place in the order when earlier rules are hidden") {
    Fixture f;
    // Edit and Delete act on `row`, so it must be the index among all the student's rules.
    RulesScreen screen = f.controller.rulesScreen(QStringLiteral("flarn"));
    REQUIRE(screen.userRules.size() == 1);
    CHECK(screen.userRules.at(0).matchText == QStringLiteral("flarn"));
    CHECK(screen.userRules.at(0).row == 2);

    screen = f.controller.rulesScreen(QStringLiteral("dining"));
    REQUIRE(screen.userRules.size() == 2);
    CHECK(screen.userRules.at(0).row == 0);
    CHECK(screen.userRules.at(1).row == 2);

    // Acting on the row the screen gave removes that rule and no other.
    REQUIRE(f.controller.removeRule(screen.userRules.at(1).row));
    CHECK(matchTexts(f.controller.rulesScreen().userRules) == QStringList{"zorbo", "quibble"});
}

TEST_CASE("Rules screen: built-in rules are filtered by their word and by their category name") {
    Fixture f;

    const QString category = QStringLiteral("subscriptions");
    RulesScreen screen = f.controller.rulesScreen(category);
    REQUIRE(builtInCountMatching(category) > 0);
    CHECK(screen.builtInRules.size() == builtInCountMatching(category));
    for (const RuleRow &row : screen.builtInRules) {
        INFO(row.matchText.toStdString());
        CHECK(row.builtIn);
        CHECK(row.category.contains(category, Qt::CaseInsensitive));
    }

    const QString word = QStringLiteral("SPOTIFY");
    screen = f.controller.rulesScreen(word);
    REQUIRE(builtInCountMatching(word) > 0);
    CHECK(screen.builtInRules.size() == builtInCountMatching(word));
    for (const RuleRow &row : screen.builtInRules) {
        CHECK((row.matchText.contains(word, Qt::CaseInsensitive) ||
               row.category.contains(word, Qt::CaseInsensitive)));
    }
    CHECK(screen.builtInTotal == builtInCategoryRules().size());
    CHECK(screen.userRules.isEmpty());
}

TEST_CASE("Rules screen: a built-in rule turned off still shows in a search, marked off") {
    Fixture f;
    REQUIRE(f.controller.setBuiltInRuleEnabled("Spotify", false));
    const RulesScreen screen = f.controller.rulesScreen(QStringLiteral("spotify"));
    REQUIRE_FALSE(screen.builtInRules.isEmpty());
    bool found = false;
    for (const RuleRow &row : screen.builtInRules)
        if (row.matchText == QStringLiteral("Spotify")) {
            found = true;
            CHECK_FALSE(row.enabled);
        }
    CHECK(found);
}

TEST_CASE("Rules screen: a search that finds nothing empties both lists and keeps the totals") {
    Fixture f;
    const RulesScreen screen = f.controller.rulesScreen(QStringLiteral("qqqzzz"));
    CHECK(screen.userRules.isEmpty());
    CHECK(screen.builtInRules.isEmpty());
    CHECK(screen.userTotal == 3);
    CHECK(screen.builtInTotal == builtInCategoryRules().size());
    CHECK(screen.search == QStringLiteral("qqqzzz"));
}

TEST_CASE("Rules screen: the search is stored trimmed with inner spaces collapsed") {
    Fixture f;
    CHECK(f.controller.rulesScreen(QStringLiteral("  trader    joe  ")).search ==
          QStringLiteral("trader joe"));
    CHECK(f.controller.rulesScreen(QStringLiteral("dining")).search == QStringLiteral("dining"));
    CHECK(f.controller.rulesScreen().search.isEmpty());
    // The collapsed search is what filters: "dining    out" finds the Dining out rules.
    CHECK(matchTexts(f.controller.rulesScreen(QStringLiteral("  dining    out ")).userRules) ==
          QStringList{"zorbo", "flarn"});
}

TEST_CASE("Rules screen: a student with no rules has a total of 0 whatever is searched") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    RulesScreen screen = controller.rulesScreen();
    CHECK(screen.userRules.isEmpty());
    CHECK(screen.userTotal == 0);
    screen = controller.rulesScreen(QStringLiteral("dining"));
    CHECK(screen.userRules.isEmpty());
    CHECK(screen.userTotal == 0);
    CHECK(screen.builtInTotal == builtInCategoryRules().size());
}

TEST_CASE("Rules sections: both start unfolded, and each fold is set on its own") {
    Fixture f;
    CHECK_FALSE(f.model.yourRulesCollapsed());
    CHECK_FALSE(f.model.builtInRulesCollapsed());
    RulesScreen screen = f.controller.rulesScreen();
    CHECK_FALSE(screen.userCollapsed);
    CHECK_FALSE(screen.builtInCollapsed);

    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    screen = f.controller.rulesScreen();
    CHECK(screen.userCollapsed);
    CHECK_FALSE(screen.builtInCollapsed);
    CHECK(f.model.yourRulesCollapsed());
    CHECK_FALSE(f.model.builtInRulesCollapsed());

    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, true));
    screen = f.controller.rulesScreen();
    CHECK(screen.userCollapsed);
    CHECK(screen.builtInCollapsed);

    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, false));
    screen = f.controller.rulesScreen();
    CHECK_FALSE(screen.userCollapsed);
    CHECK(screen.builtInCollapsed);

    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::BuiltIn, false));
    screen = f.controller.rulesScreen();
    CHECK_FALSE(screen.userCollapsed);
    CHECK_FALSE(screen.builtInCollapsed);
}

TEST_CASE("Rules sections: setting the fold it already has changes nothing") {
    Fixture f;
    CHECK_FALSE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, false));
    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    CHECK_FALSE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    CHECK(f.controller.rulesScreen().userCollapsed);
}

TEST_CASE("Rules sections: folding leaves the rules and the search results alone") {
    Fixture f;
    REQUIRE(f.controller.setRulesSectionCollapsed(RulesSection::Yours, true));
    // The saved fold is only a flag: the screen still lists the rows, and the totals are full.
    const RulesScreen screen = f.controller.rulesScreen(QStringLiteral("dining"));
    CHECK(screen.userCollapsed);
    CHECK(matchTexts(screen.userRules) == QStringList{"zorbo", "flarn"});
    CHECK(screen.userTotal == 3);
    CHECK(f.model.rules().size() == 3);
}

TEST_CASE("Rules matching is unchanged: the student's rule wins and a built-in matches whole words") {
    Fixture f;
    // A user rule is checked before the built-in Walmart, and is a plain substring.
    REQUIRE(f.controller.addRule("walmart", "Other", false));
    CHECK(f.controller.suggestCategory("Walmart #123") == QStringLiteral("Other"));
    CHECK(f.controller.suggestCategory("Zorbo Cafe") == QStringLiteral("Dining out"));
    CHECK(f.controller.suggestCategory("zorbos") == QStringLiteral("Dining out"));

    // A built-in rule needs the whole word: "Target" skips "Targeted" but finds "Target run".
    CHECK_FALSE(suggestedCategory("Targeted ad", {}, {}).has_value());
    CHECK(suggestedCategory("Target run", {}, {}).has_value());

    // Searching the Rules page does not change any of it.
    f.controller.rulesScreen(QStringLiteral("walmart"));
    CHECK(f.controller.suggestCategory("Walmart #123") == QStringLiteral("Other"));
}
