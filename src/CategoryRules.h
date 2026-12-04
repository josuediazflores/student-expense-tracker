#pragma once

// Category rules: "if the name contains Walmart, the category is Groceries". A rule only
// suggests a category when an expense is named; it never changes a saved expense by itself.

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

struct CategoryRule {
    QString matchText;  // trimmed, inner spaces collapsed, case kept for display
    QString category;   // one of ruleCategories(), spelled as it is there
};

// A rule's match text must be at least this long, so "a" cannot catch every expense.
constexpr qsizetype minRuleMatchLength = 2;
constexpr qsizetype maxRuleMatchLength = 60;

// The built-in category for anything bought with SCU dining points (it was "Meal plan").
inline const QString kDiningPointsCategory = QStringLiteral("Dining points");

// The categories a rule may name, in picker order: Dining points, Groceries, Dining out,
// Rent & utilities, Transport, Travel, School supplies, Shopping, Subscriptions,
// Entertainment, Health & wellness, Other.
const QStringList &ruleCategories();

// The rules the app ships with, checked after the student's own. Each is named by its match
// text, which is how one is turned off.
const QVector<CategoryRule> &builtInCategoryRules();

// Text as rules compare it: trimmed, inner spaces collapsed to one, case folded.
QString normalizedRuleText(const QString &text);

// True when the name contains the match text, ignoring case and extra spaces. An empty
// name or match text never matches.
bool ruleMatches(const QString &name, const QString &matchText);

// True when the search (trimmed, inner spaces collapsed) is empty, or the rule's match text or
// category contains it, ignoring case. A plain substring test: no wildcards.
bool ruleMatchesSearch(const QString &matchText, const QString &category, const QString &search);

// The whole-word match the built-in rules use: the match text must be found where each edge
// that is a letter or digit has no letter or digit right beside it, so "Target" skips
// "Targeted" but "Disney+" and "AT&T" still match. Every occurrence is tried; an empty name
// or match text never matches.
bool builtInRuleMatches(const QString &name, const QString &matchText);

// The category of the first rule, in order, whose match text the name contains.
std::optional<QString> categoryFor(const QString &name, const QVector<CategoryRule> &rules);

// The student's rules first (substring match), in their order, then the built-in rules
// (whole-word match) that are not turned off (disabledBuiltIns holds built-in match texts,
// compared ignoring case).
std::optional<QString> suggestedCategory(const QString &name,
                                         const QVector<CategoryRule> &userRules,
                                         const QStringList &disabledBuiltIns);

// What the expense sheet's category becomes while a name is typed. A rule's category fills
// it in, and a later name with no match puts back what was there, but a category the
// student picked by hand is never replaced.
class CategoryAutofill {
public:
    // The sheet opened with this category showing.
    void reset(const QString &category);
    // The student picked a category by hand.
    void pick(const QString &category);
    // The name changed; suggestion is the matching rule's category, if any. Returns the
    // category the sheet should show.
    QString nameChanged(const std::optional<QString> &suggestion);
    QString category() const { return current_; }
    bool pickedByHand() const { return byHand_; }

private:
    QString initial_;
    QString current_;
    bool byHand_ = false;
};
