#include "CategoryRules.h"

const QStringList &ruleCategories() {
    static const QStringList categories{
        kDiningPointsCategory,             QStringLiteral("Groceries"),
        QStringLiteral("Dining out"),      QStringLiteral("Rent & utilities"),
        QStringLiteral("Transport"),       QStringLiteral("Travel"),
        QStringLiteral("School supplies"), QStringLiteral("Shopping"),
        QStringLiteral("Subscriptions"),   QStringLiteral("Entertainment"),
        QStringLiteral("Health & wellness"), QStringLiteral("Other")};
    return categories;
}

const QVector<CategoryRule> &builtInCategoryRules() {
    // Checked in this order, so the more specific text wins: "Amazon Prime" (Subscriptions)
    // before "Amazon" (Shopping), "Uber Eats" (Dining out) before "Uber" (Transport),
    // "Rent-A-Car" / "Rent A Car" (Travel), "Rent the Runway" and "Rent-A-Center" (Shopping)
    // before "Rent" (a student's rent).
    static const QVector<CategoryRule> rules = {
        {QStringLiteral("Prime Day"), QStringLiteral("Shopping")},
        {QStringLiteral("Amazon Prime"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Prime Video"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Spotify"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Netflix"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Hulu"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Disney+"), QStringLiteral("Subscriptions")},
        {QStringLiteral("YouTube Premium"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Apple Music"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Apple.com/bill"), QStringLiteral("Subscriptions")},
        {QStringLiteral("iCloud"), QStringLiteral("Subscriptions")},
        {QStringLiteral("ChatGPT"), QStringLiteral("Subscriptions")},
        {QStringLiteral("HBO Max"), QStringLiteral("Subscriptions")},
        {QStringLiteral("Uber Eats"), QStringLiteral("Dining out")},
        // Statement forms of Uber Eats, so the plain "Uber" rule doesn't take them.
        {QStringLiteral("Uber *Eats"), QStringLiteral("Dining out")},
        {QStringLiteral("Uber* Eats"), QStringLiteral("Dining out")},
        {QStringLiteral("Uber*Eats"), QStringLiteral("Dining out")},
        {QStringLiteral("UberEats"), QStringLiteral("Dining out")},
        {QStringLiteral("DoorDash"), QStringLiteral("Dining out")},
        {QStringLiteral("Grubhub"), QStringLiteral("Dining out")},
        {QStringLiteral("Starbucks"), QStringLiteral("Dining out")},
        {QStringLiteral("Philz"), QStringLiteral("Dining out")},
        {QStringLiteral("Chipotle"), QStringLiteral("Dining out")},
        {QStringLiteral("McDonald's"), QStringLiteral("Dining out")},
        {QStringLiteral("Panda Express"), QStringLiteral("Dining out")},
        {QStringLiteral("In-N-Out"), QStringLiteral("Dining out")},
        {QStringLiteral("Chick-fil-A"), QStringLiteral("Dining out")},
        {QStringLiteral("Safeway"), QStringLiteral("Groceries")},
        {QStringLiteral("Trader Joe's"), QStringLiteral("Groceries")},
        {QStringLiteral("Whole Foods"), QStringLiteral("Groceries")},
        {QStringLiteral("Costco"), QStringLiteral("Groceries")},
        {QStringLiteral("Lucky"), QStringLiteral("Groceries")},
        {QStringLiteral("Smart & Final"), QStringLiteral("Groceries")},
        {QStringLiteral("99 Ranch"), QStringLiteral("Groceries")},
        {QStringLiteral("Sprouts"), QStringLiteral("Groceries")},
        {QStringLiteral("Grocery Outlet"), QStringLiteral("Groceries")},
        // SCU dining places, all paid with points. Full names only: "slice", "poke" and "deli"
        // alone would catch places off campus.
        {QStringLiteral("Benson"), kDiningPointsCategory},
        {QStringLiteral("SCU Dining"), kDiningPointsCategory},
        {QStringLiteral("Cellar Market"), kDiningPointsCategory},
        {QStringLiteral("La Parilla"), kDiningPointsCategory},
        {QStringLiteral("Trattoria"), kDiningPointsCategory},
        {QStringLiteral("The Slice"), kDiningPointsCategory},
        {QStringLiteral("Global Grill"), kDiningPointsCategory},
        {QStringLiteral("Spice Market"), kDiningPointsCategory},
        {QStringLiteral("Fire Grill"), kDiningPointsCategory},
        {QStringLiteral("Poke & Sushi"), kDiningPointsCategory},
        {QStringLiteral("Poke and Sushi"), kDiningPointsCategory},
        {QStringLiteral("Chef's Table"), kDiningPointsCategory},
        {QStringLiteral("Simply Oasis"), kDiningPointsCategory},
        {QStringLiteral("Stacks Deli"), kDiningPointsCategory},
        {QStringLiteral("Soup/Salad Bar"), kDiningPointsCategory},
        {QStringLiteral("Mission Bakery"), kDiningPointsCategory},
        {QStringLiteral("Uber"), QStringLiteral("Transport")},
        {QStringLiteral("Lyft"), QStringLiteral("Transport")},
        {QStringLiteral("Shell"), QStringLiteral("Transport")},
        {QStringLiteral("Chevron"), QStringLiteral("Transport")},
        {QStringLiteral("Caltrain"), QStringLiteral("Transport")},
        {QStringLiteral("VTA"), QStringLiteral("Transport")},
        {QStringLiteral("Clipper"), QStringLiteral("Transport")},
        {QStringLiteral("BART"), QStringLiteral("Transport")},
        {QStringLiteral("Arco"), QStringLiteral("Transport")},
        {QStringLiteral("Parking"), QStringLiteral("Transport")},
        {QStringLiteral("Airbnb"), QStringLiteral("Travel")},
        {QStringLiteral("Amtrak"), QStringLiteral("Travel")},
        {QStringLiteral("Expedia"), QStringLiteral("Travel")},
        {QStringLiteral("Airlines"), QStringLiteral("Travel")},
        {QStringLiteral("Flight"), QStringLiteral("Travel")},
        {QStringLiteral("Hotel"), QStringLiteral("Travel")},
        {QStringLiteral("Greyhound"), QStringLiteral("Travel")},
        {QStringLiteral("FlixBus"), QStringLiteral("Travel")},
        {QStringLiteral("SJC"), QStringLiteral("Travel")},
        {QStringLiteral("SFO"), QStringLiteral("Travel")},
        {QStringLiteral("Bookstore"), QStringLiteral("School supplies")},
        {QStringLiteral("Staples"), QStringLiteral("School supplies")},
        {QStringLiteral("Office Depot"), QStringLiteral("School supplies")},
        {QStringLiteral("Chegg"), QStringLiteral("School supplies")},
        {QStringLiteral("Pearson"), QStringLiteral("School supplies")},
        {QStringLiteral("Walmart"), QStringLiteral("Shopping")},
        {QStringLiteral("Target"), QStringLiteral("Shopping")},
        {QStringLiteral("Amazon"), QStringLiteral("Shopping")},
        {QStringLiteral("Apple Store"), QStringLiteral("Shopping")},
        {QStringLiteral("Best Buy"), QStringLiteral("Shopping")},
        {QStringLiteral("IKEA"), QStringLiteral("Shopping")},
        {QStringLiteral("Uniqlo"), QStringLiteral("Shopping")},
        {QStringLiteral("Valley Fair"), QStringLiteral("Shopping")},
        {QStringLiteral("Rent-A-Car"), QStringLiteral("Travel")},
        {QStringLiteral("Rent the Runway"), QStringLiteral("Shopping")},
        {QStringLiteral("Rent A Car"), QStringLiteral("Travel")},
        {QStringLiteral("Rent-A-Center"), QStringLiteral("Shopping")},
        {QStringLiteral("Rent"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("PG&E"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("Silicon Valley Power"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("Comcast"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("Xfinity"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("AT&T"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("T-Mobile"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("Verizon"), QStringLiteral("Rent & utilities")},
        {QStringLiteral("AMC"), QStringLiteral("Entertainment")},
        {QStringLiteral("Cinemark"), QStringLiteral("Entertainment")},
        {QStringLiteral("Ticketmaster"), QStringLiteral("Entertainment")},
        {QStringLiteral("Eventbrite"), QStringLiteral("Entertainment")},
        {QStringLiteral("Great America"), QStringLiteral("Entertainment")},
        {QStringLiteral("Steam"), QStringLiteral("Entertainment")},
        {QStringLiteral("PlayStation"), QStringLiteral("Entertainment")},
        {QStringLiteral("Nintendo"), QStringLiteral("Entertainment")},
        {QStringLiteral("Xbox"), QStringLiteral("Entertainment")},
        {QStringLiteral("CVS"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Walgreens"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Cowell"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Pharmacy"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Planet Fitness"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Great Clips"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Supercuts"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Ulta"), QStringLiteral("Health & wellness")},
        {QStringLiteral("Sephora"), QStringLiteral("Health & wellness")},
    };
    return rules;
}

QString normalizedRuleText(const QString &text) { return text.simplified().toCaseFolded(); }

bool ruleMatches(const QString &name, const QString &matchText) {
    const QString needle = normalizedRuleText(matchText);
    const QString haystack = normalizedRuleText(name);
    return !needle.isEmpty() && !haystack.isEmpty() && haystack.contains(needle);
}

bool ruleMatchesSearch(const QString &matchText, const QString &category, const QString &search) {
    const QString needle = normalizedRuleText(search);
    return needle.isEmpty() || normalizedRuleText(matchText).contains(needle) ||
           normalizedRuleText(category).contains(needle);
}

bool builtInRuleMatches(const QString &name, const QString &matchText) {
    const QString needle = normalizedRuleText(matchText);
    const QString haystack = normalizedRuleText(name);
    if (needle.isEmpty() || haystack.isEmpty()) return false;
    // Only an edge that is a letter or digit needs a clean break, so "Disney+" and "AT&T"
    // still match when punctuation or a space follows them.
    const bool wordAtStart = needle.front().isLetterOrNumber();
    const bool wordAtEnd = needle.back().isLetterOrNumber();
    for (qsizetype at = haystack.indexOf(needle); at >= 0; at = haystack.indexOf(needle, at + 1)) {
        const qsizetype after = at + needle.size();
        if (wordAtStart && at > 0 && haystack.at(at - 1).isLetterOrNumber()) continue;
        if (wordAtEnd && after < haystack.size() && haystack.at(after).isLetterOrNumber()) continue;
        return true;
    }
    return false;
}

std::optional<QString> categoryFor(const QString &name, const QVector<CategoryRule> &rules) {
    for (const CategoryRule &rule : rules)
        if (ruleMatches(name, rule.matchText)) return rule.category;
    return std::nullopt;
}

std::optional<QString> suggestedCategory(const QString &name,
                                         const QVector<CategoryRule> &userRules,
                                         const QStringList &disabledBuiltIns) {
    if (const auto own = categoryFor(name, userRules)) return own;
    for (const CategoryRule &rule : builtInCategoryRules()) {
        if (disabledBuiltIns.contains(rule.matchText, Qt::CaseInsensitive)) continue;
        if (builtInRuleMatches(name, rule.matchText)) return rule.category;
    }
    return std::nullopt;
}

void CategoryAutofill::reset(const QString &category) {
    initial_ = category;
    current_ = category;
    byHand_ = false;
}

void CategoryAutofill::pick(const QString &category) {
    current_ = category;
    byHand_ = true;
}

QString CategoryAutofill::nameChanged(const std::optional<QString> &suggestion) {
    if (byHand_) return current_;
    current_ = suggestion ? *suggestion : initial_;
    return current_;
}
