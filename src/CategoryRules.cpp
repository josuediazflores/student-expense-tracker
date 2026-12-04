#include "CategoryRules.h"

const QStringList &ruleCategories() {
    static const QStringList categories{
        QStringLiteral("Meal plan"),       QStringLiteral("Groceries"), QStringLiteral("Dining out"),
        QStringLiteral("Transport"),       QStringLiteral("School supplies"),
        QStringLiteral("Other")};
    return categories;
}

const QVector<CategoryRule> &builtInCategoryRules() {
    // Checked in this order, so "Uber Eats" (Dining out) wins over "Uber" (Transport).
    static const QVector<CategoryRule> rules = {
        {QStringLiteral("Safeway"), QStringLiteral("Groceries")},
        {QStringLiteral("Trader Joe's"), QStringLiteral("Groceries")},
        {QStringLiteral("Whole Foods"), QStringLiteral("Groceries")},
        {QStringLiteral("Costco"), QStringLiteral("Groceries")},
        {QStringLiteral("Walmart"), QStringLiteral("Groceries")},
        {QStringLiteral("Target"), QStringLiteral("Groceries")},
        {QStringLiteral("Lucky"), QStringLiteral("Groceries")},
        {QStringLiteral("Starbucks"), QStringLiteral("Dining out")},
        {QStringLiteral("Chipotle"), QStringLiteral("Dining out")},
        {QStringLiteral("McDonald's"), QStringLiteral("Dining out")},
        {QStringLiteral("Panda Express"), QStringLiteral("Dining out")},
        {QStringLiteral("DoorDash"), QStringLiteral("Dining out")},
        {QStringLiteral("Uber Eats"), QStringLiteral("Dining out")},
        {QStringLiteral("Uber"), QStringLiteral("Transport")},
        {QStringLiteral("Lyft"), QStringLiteral("Transport")},
        {QStringLiteral("Shell"), QStringLiteral("Transport")},
        {QStringLiteral("Chevron"), QStringLiteral("Transport")},
        {QStringLiteral("Caltrain"), QStringLiteral("Transport")},
        {QStringLiteral("VTA"), QStringLiteral("Transport")},
        {QStringLiteral("Clipper"), QStringLiteral("Transport")},
        {QStringLiteral("Bookstore"), QStringLiteral("School supplies")},
        {QStringLiteral("Amazon"), QStringLiteral("School supplies")},
        {QStringLiteral("Staples"), QStringLiteral("School supplies")},
        {QStringLiteral("Benson"), QStringLiteral("Meal plan")},
        {QStringLiteral("SCU Dining"), QStringLiteral("Meal plan")},
    };
    return rules;
}

QString normalizedRuleText(const QString &text) { return text.simplified().toCaseFolded(); }

bool ruleMatches(const QString &name, const QString &matchText) {
    const QString needle = normalizedRuleText(matchText);
    const QString haystack = normalizedRuleText(name);
    return !needle.isEmpty() && !haystack.isEmpty() && haystack.contains(needle);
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
    QVector<CategoryRule> enabled;
    for (const CategoryRule &rule : builtInCategoryRules()) {
        if (!disabledBuiltIns.contains(rule.matchText, Qt::CaseInsensitive)) enabled.append(rule);
    }
    return categoryFor(name, enabled);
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
