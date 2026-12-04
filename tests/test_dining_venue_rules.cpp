// The built-in rules for SCU dining places (docs/plans/dining-log.md, rule 11) and the renamed
// category: each venue name goes to "Dining points" with no student rules, nothing generic
// does, each rule can be turned off, and "Meal plan" is gone from the category list.
#include "doctest.h"

#include "CategoryRules.h"

#include <QString>
#include <QStringList>

namespace {
struct Venue {
    const char *name;     // a realistic expense name
    const char *ruleText; // the built-in rule's match text, as the Rules page turns it off
};

const Venue kVenues[] = {
    {"SCU Dining", "SCU Dining"},
    {"Mission Bakery and Cafe", "Mission Bakery"},
    {"The Cellar Market", "Cellar Market"},
    {"La Parilla", "La Parilla"},
    {"Poke and Sushi", "Poke and Sushi"},
    {"Poke & Sushi", "Poke & Sushi"},
    {"Chef's Table", "Chef's Table"},
    {"Soup/Salad Bar", "Soup/Salad Bar"},
    {"Stacks Deli", "Stacks Deli"},
    {"Global Grill", "Global Grill"},
    {"Spice Market", "Spice Market"},
    {"Fire Grill", "Fire Grill"},
    {"Simply Oasis", "Simply Oasis"},
    {"Trattoria", "Trattoria"},
    {"The Slice", "The Slice"},
    {"Benson", "Benson"},
};

QString suggested(const QString &name, const QStringList &disabled = {}) {
    return suggestedCategory(name, {}, disabled).value_or(QStringLiteral("<none>"));
}
}  // namespace

TEST_CASE("Dining venues: each SCU dining place goes to Dining points with no student rules") {
    for (const Venue &v : kVenues) {
        INFO(v.name);
        CHECK(suggested(QString::fromUtf8(v.name)) == QStringLiteral("Dining points"));
    }
}

TEST_CASE("Dining venues: the match is whole words and ignores case") {
    CHECK(suggested("scu dining") == QStringLiteral("Dining points"));
    CHECK(suggested("BENSON CENTER") == QStringLiteral("Dining points"));
    CHECK(suggested("lunch at la parilla") == QStringLiteral("Dining points"));
    CHECK(suggested("Bensonhurst") != QStringLiteral("Dining points"));
}

TEST_CASE("Dining venues: each place has a built-in rule to Dining points") {
    for (const Venue &v : kVenues) {
        INFO(v.ruleText);
        bool found = false;
        for (const CategoryRule &rule : builtInCategoryRules()) {
            if (rule.matchText.compare(QString::fromUtf8(v.ruleText), Qt::CaseInsensitive) != 0) continue;
            found = true;
            CHECK(rule.category == QStringLiteral("Dining points"));
        }
        CHECK(found);
    }
}

TEST_CASE("Dining venues: Pizza slice at Costco is Groceries and not Dining points") {
    CHECK(suggested("Pizza slice at Costco") == QStringLiteral("Groceries"));
}

TEST_CASE("Dining venues: bare generic words are not Dining points") {
    CHECK(suggested("poke bowl") != QStringLiteral("Dining points"));
    CHECK(suggested("deli sandwich") != QStringLiteral("Dining points"));
    CHECK(suggested("slice of pizza") != QStringLiteral("Dining points"));
}

TEST_CASE("Dining venues: each rule can be turned off on the Rules page") {
    for (const Venue &v : kVenues) {
        INFO(v.name);
        const QStringList off{QString::fromUtf8(v.ruleText)};
        CHECK(suggested(QString::fromUtf8(v.name), off) != QStringLiteral("Dining points"));
    }
}

TEST_CASE("Dining venues: turning one rule off leaves the others on") {
    CHECK(suggested("Benson", {"SCU Dining"}) == QStringLiteral("Dining points"));
    CHECK(suggested("SCU Dining", {"Benson"}) == QStringLiteral("Dining points"));
    CHECK(suggested("Stacks Deli", {"Benson", "Trattoria"}) == QStringLiteral("Dining points"));
}

TEST_CASE("Dining venues: Dining points is first in the category list and Meal plan is gone") {
    const QStringList &categories = ruleCategories();
    REQUIRE_FALSE(categories.isEmpty());
    CHECK(categories.first() == QStringLiteral("Dining points"));
    CHECK_FALSE(categories.contains(QStringLiteral("Meal plan")));
    CHECK(categories.size() == 12);
    CHECK(kDiningPointsCategory == QStringLiteral("Dining points"));
}
