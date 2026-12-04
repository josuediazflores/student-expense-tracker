// The 12 student categories and their built-in rules (feature CATS). The expectations are
// written from the plan (docs/plans/more-categories.md): the list, the rule table in its
// order, whole-word matching for built-ins, and substring matching for the student's own
// rules. Every example name below is hand-written; none is read back from the rule table.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetModel.h"
#include "CategoryRules.h"
#include "persistence_test_support.h"

#include <QSet>

using namespace persistence_test;

namespace {
CategoryRule rule(const QString &match, const QString &category) { return {match, category}; }

QString suggested(const QString &name, const QVector<CategoryRule> &user = {},
                  const QStringList &disabled = {}) {
    return suggestedCategory(name, user, disabled).value_or(QStringLiteral("<none>"));
}

// One example name: the built-in rule (by match text) that should catch it first, and the
// category that rule gives.
struct Example {
    const char *name;
    const char *rule;
    const char *category;
};

// Every built-in rule of the plan has at least one example here that no earlier rule takes.
const QVector<Example> &examples() {
    static const QVector<Example> table = {
        // 1. Subscriptions
        {"Amazon Prime Day", "Prime Day", "Shopping"},
        {"Amazon Prime renewal", "Amazon Prime", "Subscriptions"},
        {"Prime Video rental", "Prime Video", "Subscriptions"},
        {"Spotify Premium", "Spotify", "Subscriptions"},
        {"Netflix", "Netflix", "Subscriptions"},
        {"Hulu", "Hulu", "Subscriptions"},
        {"Disney+ annual", "Disney+", "Subscriptions"},
        {"YouTube Premium family", "YouTube Premium", "Subscriptions"},
        {"Apple Music student", "Apple Music", "Subscriptions"},
        {"APPLE.COM/BILL", "Apple.com/bill", "Subscriptions"},
        {"iCloud storage", "iCloud", "Subscriptions"},
        {"ChatGPT Plus", "ChatGPT", "Subscriptions"},
        {"HBO Max", "HBO Max", "Subscriptions"},
        // 2. Dining out
        {"Uber Eats order", "Uber Eats", "Dining out"},
        {"UBER *EATS PENDING", "Uber *Eats", "Dining out"},
        {"UBER* EATS", "Uber* Eats", "Dining out"},
        {"UBER*EATS 8005928996", "Uber*Eats", "Dining out"},
        {"UberEats order", "UberEats", "Dining out"},
        {"DoorDash", "DoorDash", "Dining out"},
        {"Grubhub order", "Grubhub", "Dining out"},
        {"Starbucks", "Starbucks", "Dining out"},
        {"Philz Coffee", "Philz", "Dining out"},
        {"Chipotle", "Chipotle", "Dining out"},
        {"McDonald's #4412", "McDonald's", "Dining out"},
        {"Panda Express", "Panda Express", "Dining out"},
        {"In-N-Out Burger", "In-N-Out", "Dining out"},
        {"Chick-fil-A #22", "Chick-fil-A", "Dining out"},
        // 3. Groceries
        {"Safeway #1234", "Safeway", "Groceries"},
        {"Trader Joe's", "Trader Joe's", "Groceries"},
        {"Whole Foods Market", "Whole Foods", "Groceries"},
        {"Costco", "Costco", "Groceries"},
        {"Lucky Supermarket", "Lucky", "Groceries"},
        {"Smart & Final", "Smart & Final", "Groceries"},
        {"99 Ranch Market", "99 Ranch", "Groceries"},
        {"Sprouts Farmers Market", "Sprouts", "Groceries"},
        {"Grocery Outlet", "Grocery Outlet", "Groceries"},
        // 4. Dining points
        {"Benson Memorial Center", "Benson", "Dining points"},
        {"SCU Dining plan", "SCU Dining", "Dining points"},
        {"Cellar Market", "Cellar Market", "Dining points"},
        {"La Parilla burrito", "La Parilla", "Dining points"},
        {"Trattoria pasta night", "Trattoria", "Dining points"},
        {"The Slice pizza", "The Slice", "Dining points"},
        {"Global Grill lunch", "Global Grill", "Dining points"},
        {"Spice Market bowl", "Spice Market", "Dining points"},
        {"Fire Grill dinner", "Fire Grill", "Dining points"},
        {"Poke & Sushi bowl", "Poke & Sushi", "Dining points"},
        {"Poke and Sushi bowl", "Poke and Sushi", "Dining points"},
        {"Chef's Table dinner", "Chef's Table", "Dining points"},
        {"Simply Oasis lunch", "Simply Oasis", "Dining points"},
        {"Stacks Deli sandwich", "Stacks Deli", "Dining points"},
        {"Soup/Salad Bar lunch", "Soup/Salad Bar", "Dining points"},
        {"Mission Bakery and Cafe", "Mission Bakery", "Dining points"},
        // 5. Transport
        {"Uber ride", "Uber", "Transport"},
        {"Uber trip", "Uber", "Transport"},
        {"UBER *TRIP", "Uber", "Transport"},
        {"Lyft to campus", "Lyft", "Transport"},
        {"Shell gas", "Shell", "Transport"},
        {"Chevron", "Chevron", "Transport"},
        {"Caltrain monthly pass", "Caltrain", "Transport"},
        {"VTA day pass", "VTA", "Transport"},
        {"Clipper card reload", "Clipper", "Transport"},
        {"BART ticket", "BART", "Transport"},
        {"Arco", "Arco", "Transport"},
        {"Parking garage", "Parking", "Transport"},
        // 6. Travel
        {"Airbnb Tahoe", "Airbnb", "Travel"},
        {"Amtrak to Sacramento", "Amtrak", "Travel"},
        {"Expedia", "Expedia", "Travel"},
        {"United Airlines", "Airlines", "Travel"},
        {"Flight home", "Flight", "Travel"},
        {"Hotel Valencia", "Hotel", "Travel"},
        {"Greyhound", "Greyhound", "Travel"},
        {"FlixBus", "FlixBus", "Travel"},
        {"SJC airport", "SJC", "Travel"},
        {"SFO Terminal 2 snacks", "SFO", "Travel"},
        // 7. School supplies
        {"SCU Bookstore", "Bookstore", "School supplies"},
        {"Staples", "Staples", "School supplies"},
        {"Office Depot", "Office Depot", "School supplies"},
        {"Chegg", "Chegg", "School supplies"},
        {"Pearson MyLab", "Pearson", "School supplies"},
        // 8. Shopping
        {"Walmart Supercenter", "Walmart", "Shopping"},
        {"Target run", "Target", "Shopping"},
        {"Amazon.com order", "Amazon", "Shopping"},
        {"Apple Store Valley Fair", "Apple Store", "Shopping"},
        {"Best Buy", "Best Buy", "Shopping"},
        {"IKEA", "IKEA", "Shopping"},
        {"Uniqlo", "Uniqlo", "Shopping"},
        {"Valley Fair mall", "Valley Fair", "Shopping"},
        // 9. Rent & utilities
        {"Enterprise Rent-A-Car", "Rent-A-Car", "Travel"},
        {"Rent the Runway", "Rent the Runway", "Shopping"},
        {"Alamo Rent A Car", "Rent A Car", "Travel"},
        {"Budget Rent A Car", "Rent A Car", "Travel"},
        {"rent a car for break", "Rent A Car", "Travel"},
        {"Rent-A-Center lease", "Rent-A-Center", "Shopping"},
        {"Rent December", "Rent", "Rent & utilities"},
        {"PG&E", "PG&E", "Rent & utilities"},
        {"Silicon Valley Power bill", "Silicon Valley Power", "Rent & utilities"},
        {"Comcast", "Comcast", "Rent & utilities"},
        {"Xfinity", "Xfinity", "Rent & utilities"},
        {"AT&T bill", "AT&T", "Rent & utilities"},
        {"T-Mobile", "T-Mobile", "Rent & utilities"},
        {"Verizon", "Verizon", "Rent & utilities"},
        // 10. Entertainment
        {"AMC Theatres", "AMC", "Entertainment"},
        {"Cinemark", "Cinemark", "Entertainment"},
        {"Ticketmaster", "Ticketmaster", "Entertainment"},
        {"Eventbrite", "Eventbrite", "Entertainment"},
        {"Great America tickets", "Great America", "Entertainment"},
        {"Steam wallet", "Steam", "Entertainment"},
        {"PlayStation Store", "PlayStation", "Entertainment"},
        {"Nintendo eShop", "Nintendo", "Entertainment"},
        {"Xbox Game Pass", "Xbox", "Entertainment"},
        // 11. Health & wellness
        {"CVS", "CVS", "Health & wellness"},
        {"Walgreens", "Walgreens", "Health & wellness"},
        {"Cowell Center copay", "Cowell", "Health & wellness"},
        {"Campus Pharmacy", "Pharmacy", "Health & wellness"},
        {"Planet Fitness", "Planet Fitness", "Health & wellness"},
        {"Great Clips haircut", "Great Clips", "Health & wellness"},
        {"Supercuts", "Supercuts", "Health & wellness"},
        {"Ulta", "Ulta", "Health & wellness"},
        {"Sephora", "Sephora", "Health & wellness"},
    };
    return table;
}

// The matchText of the first built-in rule, in table order, that catches the name.
QString firstBuiltInMatch(const QString &name) {
    for (const CategoryRule &r : builtInCategoryRules())
        if (builtInRuleMatches(name, r.matchText)) return r.matchText;
    return QStringLiteral("<none>");
}
}  // namespace

TEST_CASE("Student categories: the picker list is the 12 plan categories, in order") {
    const QStringList expected{"Dining points",   "Groceries",     "Dining out",
                               "Rent & utilities", "Transport",    "Travel",
                               "School supplies", "Shopping",      "Subscriptions",
                               "Entertainment",   "Health & wellness", "Other"};
    CHECK(ruleCategories() == expected);
    CHECK(ruleCategories().size() == 12);
    CHECK(QSet<QString>(ruleCategories().begin(), ruleCategories().end()).size() == 12);
}

TEST_CASE("Student categories: example names get the plan's category from the built-in rules") {
    for (const Example &example : examples()) {
        CAPTURE(example.name);
        CHECK(suggested(QString::fromUtf8(example.name)) == QString::fromUtf8(example.category));
    }
}

TEST_CASE("Student categories: every built-in rule is the first match for some example") {
    QSet<QString> covered;
    for (const Example &example : examples()) {
        const QString name = QString::fromUtf8(example.name);
        CAPTURE(example.name);
        // The first rule that catches the example is the one the table says it is for.
        CHECK(firstBuiltInMatch(name) == QString::fromUtf8(example.rule));
        covered.insert(firstBuiltInMatch(name));
    }
    for (const CategoryRule &r : builtInCategoryRules()) {
        INFO("no example name reaches this built-in rule first: " << r.matchText.toStdString());
        CHECK(covered.contains(r.matchText));
    }
    // And the examples name no rule that the table does not have.
    QSet<QString> table;
    for (const CategoryRule &r : builtInCategoryRules()) table.insert(r.matchText);
    for (const Example &example : examples()) {
        INFO("an example names a rule the table lacks: " << example.rule);
        CHECK(table.contains(QString::fromUtf8(example.rule)));
    }
}

TEST_CASE("Student categories: every built-in rule names one of the 12 categories") {
    for (const CategoryRule &r : builtInCategoryRules()) {
        INFO(r.matchText.toStdString());
        CHECK(ruleCategories().contains(r.category));
    }
    // Other is where an unmatched name lands, never a built-in rule's answer.
    for (const CategoryRule &r : builtInCategoryRules()) CHECK(r.category != QStringLiteral("Other"));
}

TEST_CASE("Student categories: Walmart, Target and Amazon are Shopping, no longer Groceries or School supplies") {
    CHECK(suggested("Walmart") == QStringLiteral("Shopping"));
    CHECK(suggested("Walmart Supercenter #77") == QStringLiteral("Shopping"));
    CHECK(suggested("Target") == QStringLiteral("Shopping"));
    CHECK(suggested("TARGET T-1234") == QStringLiteral("Shopping"));
    CHECK(suggested("Amazon") == QStringLiteral("Shopping"));
    CHECK(suggested("Amazon.com order") == QStringLiteral("Shopping"));
}

TEST_CASE("Student categories: a name that hits several rules takes the first in order") {
    // Review focus 3.
    CHECK(suggested("Uber Eats order") == QStringLiteral("Dining out"));
    // The statement forms of Uber Eats are Dining out too; a plain Uber trip stays Transport.
    CHECK(suggested("UBER *EATS") == QStringLiteral("Dining out"));
    CHECK(suggested("UBER *EATS PENDING") == QStringLiteral("Dining out"));
    CHECK(suggested("UBER* EATS") == QStringLiteral("Dining out"));
    CHECK(suggested("UBER*EATS 8005928996") == QStringLiteral("Dining out"));
    CHECK(suggested("UberEats order") == QStringLiteral("Dining out"));
    CHECK(suggested("Uber trip") == QStringLiteral("Transport"));
    CHECK(suggested("UBER *TRIP") == QStringLiteral("Transport"));
    CHECK(suggested("Amazon Prime renewal") == QStringLiteral("Subscriptions"));
    CHECK(suggested("Target Starbucks") == QStringLiteral("Dining out"));
    // The same order shows through when an earlier rule is turned off.
    CHECK(suggested("Uber Eats order", {}, {"Uber Eats"}) == QStringLiteral("Transport"));
    CHECK(suggested("Amazon Prime renewal", {}, {"Amazon Prime"}) == QStringLiteral("Shopping"));
    // Subscriptions come before Shopping, Groceries before Shopping, Transport before Travel.
    CHECK(suggested("Prime Video via Amazon") == QStringLiteral("Subscriptions"));
    // Prime Day is Shopping even though Amazon Prime is a subscription.
    CHECK(suggested("Amazon Prime Day") == QStringLiteral("Shopping"));
    CHECK(suggested("Amazon Prime membership") == QStringLiteral("Subscriptions"));
    // Rent-A-Car and Rent the Runway come before a student's Rent.
    CHECK(suggested("Enterprise Rent-A-Car") == QStringLiteral("Travel"));
    CHECK(suggested("Rent the Runway") == QStringLiteral("Shopping"));
    // Car and furniture rentals are not a student's rent, however the name is spaced.
    CHECK(suggested("Alamo Rent A Car") == QStringLiteral("Travel"));
    CHECK(suggested("Budget Rent A Car") == QStringLiteral("Travel"));
    CHECK(suggested("rent a car for break") == QStringLiteral("Travel"));
    CHECK(suggested("Rent-A-Center lease") == QStringLiteral("Shopping"));
    CHECK(suggested("Rent") == QStringLiteral("Rent & utilities"));
    CHECK(suggested("September rent") == QStringLiteral("Rent & utilities"));
    CHECK(suggested("Costco Target") == QStringLiteral("Groceries"));
    CHECK(suggested("BART to SFO") == QStringLiteral("Transport"));
    CHECK(suggested("Shell station near SJC") == QStringLiteral("Transport"));
}

TEST_CASE("Student categories: look-alike names get no built-in suggestion") {
    // Review focus 1.
    const char *names[] = {"Targeted ads", "Shellfish",     "Applebee's",   "apple juice",
                           "Bartender tip", "parent gift",  "steamed buns", "Amazonian",
                           "Rental car",    "Lucky7",       "Uber6X"};
    for (const char *name : names) {
        CAPTURE(name);
        CHECK(suggested(QString::fromUtf8(name)) == QStringLiteral("<none>"));
    }
}

TEST_CASE("Student categories: builtInRuleMatches matches whole words and treats punctuation as a boundary") {
    CHECK(builtInRuleMatches("Safeway #1234", "Safeway"));
    CHECK(builtInRuleMatches("Amazon.com", "Amazon"));
    CHECK(builtInRuleMatches("UBER*TRIP", "Uber"));
    CHECK(builtInRuleMatches("Target", "Target"));
    CHECK(builtInRuleMatches("Walmart, Target", "Target"));
    CHECK_FALSE(builtInRuleMatches("Targeted", "Target"));
    CHECK_FALSE(builtInRuleMatches("Subtarget", "Target"));
    CHECK_FALSE(builtInRuleMatches("Shellfish", "Shell"));
    CHECK_FALSE(builtInRuleMatches("Bartender", "BART"));
    CHECK_FALSE(builtInRuleMatches("parent", "Rent"));
    CHECK_FALSE(builtInRuleMatches("UberX", "Uber"));
    // A digit counts as part of a word too.
    CHECK_FALSE(builtInRuleMatches("Lucky7", "Lucky"));
    CHECK_FALSE(builtInRuleMatches("199 Ranch Market", "99 Ranch"));
    CHECK(builtInRuleMatches("99 Ranch Market", "99 Ranch"));
}

TEST_CASE("Student categories: builtInRuleMatches works when the match text ends in punctuation") {
    CHECK(builtInRuleMatches("Disney+ annual", "Disney+"));
    CHECK(builtInRuleMatches("Disney+", "Disney+"));
    CHECK(builtInRuleMatches("AT&T bill", "AT&T"));
    CHECK(builtInRuleMatches("PG&E", "PG&E"));
    CHECK(builtInRuleMatches("Smart & Final", "Smart & Final"));
    CHECK(builtInRuleMatches("Trader Joe's", "Trader Joe's"));
    CHECK(builtInRuleMatches("Trader Joe's #55", "Trader Joe's"));
    CHECK(builtInRuleMatches("In-N-Out Burger", "In-N-Out"));
    CHECK_FALSE(builtInRuleMatches("Disney", "Disney+"));
    CHECK_FALSE(builtInRuleMatches("AT and T", "AT&T"));
}

TEST_CASE("Student categories: builtInRuleMatches ignores case and extra spaces and tries every occurrence") {
    CHECK(builtInRuleMatches("  SAFEWAY   #12 ", "safeway"));
    CHECK(builtInRuleMatches("Smart  &   Final", "  Smart & Final "));
    CHECK(builtInRuleMatches("trader   joe's", "Trader Joe's"));
    // The first "Target" sits inside "Targeted"; the second is a whole word.
    CHECK(builtInRuleMatches("Targeted Target", "Target"));
    CHECK(builtInRuleMatches("Shellfish at Shell", "Shell"));
    CHECK_FALSE(builtInRuleMatches("Shellfish and Shelling", "Shell"));
    CHECK_FALSE(builtInRuleMatches(QString(), "Target"));
}

TEST_CASE("Student categories: a student's own rule still matches by substring and beats a built-in") {
    // The student's "Shell" rule catches "Shellfish"; the built-in Shell rule would not.
    CHECK(suggested("Shellfish") == QStringLiteral("<none>"));
    CHECK(suggested("Shellfish", {rule("Shell", "Dining out")}) == QStringLiteral("Dining out"));
    CHECK(ruleMatches("Targeted ads", "Target"));
    CHECK(ruleMatches("Shellfish", "Shell"));
    // A student's rule beats the remapped built-in.
    CHECK(suggested("Walmart Supercenter") == QStringLiteral("Shopping"));
    CHECK(suggested("Walmart Supercenter", {rule("Walmart", "Groceries")})
          == QStringLiteral("Groceries"));
    CHECK(suggested("Spotify Premium", {rule("spot", "Entertainment")})
          == QStringLiteral("Entertainment"));
}

TEST_CASE("Student categories: a turned-off built-in rule is skipped, the others stay on") {
    CHECK(suggested("Spotify Premium", {}, {"spotify"}) == QStringLiteral("<none>"));
    CHECK(suggested("Walmart Supercenter", {}, {"Walmart"}) == QStringLiteral("<none>"));
    CHECK(suggested("Netflix", {}, {"Spotify"}) == QStringLiteral("Subscriptions"));
}

TEST_CASE("Student categories: a rule may name any of the 12 categories") {
    for (const QString &category : ruleCategories()) {
        BudgetModel model;
        QString error;
        INFO(category.toStdString());
        CHECK(model.addRule(rule("some merchant", category), &error));
        CHECK(error.isEmpty());
    }
    BudgetModel model;
    REQUIRE(model.addRule(rule("hulu plus", "shopping")));
    CHECK(model.rules().at(0).category == QStringLiteral("Shopping"));
    REQUIRE(model.addRule(rule("gym", "HEALTH & WELLNESS")));
    CHECK(model.rules().at(1).category == QStringLiteral("Health & wellness"));
    // The retired idea of a separate category is still not a category.
    QString error;
    CHECK_FALSE(model.addRule(rule("textbook", "Textbooks"), &error));
    CHECK_FALSE(error.isEmpty());
}

TEST_CASE("Student categories: the controller suggests the new categories") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    CHECK(controller.suggestCategory("Spotify Premium") == QStringLiteral("Subscriptions"));
    CHECK(controller.suggestCategory("Safeway #1234") == QStringLiteral("Groceries"));
    CHECK(controller.suggestCategory("Walmart #123") == QStringLiteral("Shopping"));
    CHECK(controller.suggestCategory("Caltrain monthly pass") == QStringLiteral("Transport"));
    CHECK(controller.suggestCategory("Flight home") == QStringLiteral("Travel"));
    CHECK(controller.suggestCategory("PG&E") == QStringLiteral("Rent & utilities"));
    CHECK(controller.suggestCategory("AMC Theatres") == QStringLiteral("Entertainment"));
    CHECK(controller.suggestCategory("Cowell Center copay") == QStringLiteral("Health & wellness"));
    CHECK(controller.suggestCategory("Cellar Market") == QStringLiteral("Dining points"));
    CHECK(controller.suggestCategory("Targeted ads").isEmpty());
    CHECK(controller.suggestCategory("Shellfish").isEmpty());
}

TEST_CASE("Student categories: the controller's suggestion follows the student's rules and turned-off built-ins") {
    BudgetModel model;
    BudgetController controller(model);
    FakeDisplay display;
    controller.setDisplay(&display);

    REQUIRE(controller.addRule("Shell", "Dining out", false));
    CHECK(controller.suggestCategory("Shellfish") == QStringLiteral("Dining out"));
    REQUIRE(controller.addRule("Walmart", "Groceries", false));
    CHECK(controller.suggestCategory("Walmart #9") == QStringLiteral("Groceries"));
    REQUIRE(controller.setBuiltInRuleEnabled("Spotify", false));
    CHECK(controller.suggestCategory("Spotify Premium").isEmpty());
    CHECK(controller.suggestCategory("Netflix") == QStringLiteral("Subscriptions"));
}
