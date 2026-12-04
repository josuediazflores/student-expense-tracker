#include "SpendingAdvisor.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>

namespace {
const char *const kCouldntRead = "Claude sent a reply the app couldn't read. Try again.";
const char *const kRefusal = "Claude declined to make a plan this time. Try again later.";
const char *const kCutOff = "Claude's reply was cut off. Try again.";
const char *const kEmptyPlan = "Claude's plan was empty. Try again.";
const char *const kUnknownCategory = "Claude suggested a category the app doesn't have. Try again.";
const char *const kNegative = "Claude suggested a negative amount. Try again.";
const char *const kTooMuch = "Claude's plan spends more than the money you have. Try again.";

constexpr int kMaxRecommendations = 5;

const char *const kSystemPrompt =
    "You are a friendly budget coach for a college student. You get this budget period's totals "
    "from the student's budgeting app as JSON. All amounts are US dollars. Recommend a budget for "
    "3 to 5 categories for the current period (the whole month, or the whole quarter when period "
    "is \"quarter\"), using only the category names listed. When available is not null, the "
    "recommended amounts together must not exceed it. Base amounts on what was spent so far, the "
    "3-month averages and the days left. week_left is how much the student can spend in the next "
    "7 days and stay on plan. Write a one-sentence summary and a one-line reason per category, in "
    "plain words, without judging the student.";

// Dollars as a number with at most 2 decimals.
QJsonValue dollars(qint64 cents) { return double(cents) / 100.0; }

QJsonValue dollarsOrNull(qint64 cents) { return cents < 0 ? QJsonValue() : dollars(cents); }

QString periodName(BudgetPeriodKind kind) {
    return kind == BudgetPeriodKind::Quarter ? QStringLiteral("quarter") : QStringLiteral("monthly");
}

QByteArray userText(const AdvisorInput &input) {
    QJsonArray categories;
    for (const AdvisorCategory &c : input.categories) {
        categories.append(QJsonObject{{"name", c.name},
                                      {"budget", dollarsOrNull(c.budgetCents)},
                                      {"spent", dollars(c.spentCents)},
                                      {"average_last_3_months", dollars(c.averageCents)}});
    }
    QJsonValue dining;
    if (input.hasDining)
        dining = QJsonObject{{"points_left", input.diningPointsLeft},
                             {"pace_points_left", input.diningPacePointsLeft}};
    const QJsonObject data{{"period", periodName(input.period)},
                           {"period_label", input.periodLabel},
                           {"money", dollarsOrNull(input.moneyCents)},
                           {"bills", dollars(input.billsCents)},
                           {"available", dollarsOrNull(SpendingAdvisor::availableCents(input))},
                           {"subscriptions_per_month", dollars(input.subscriptionsCents)},
                           {"days_left", input.daysLeft},
                           {"categories", categories},
                           {"dining", dining}};
    return QJsonDocument(data).toJson(QJsonDocument::Compact);
}

// Every object closes its keys and requires all of them; no numeric constraints, which the
// API rejects.
QJsonObject outputSchema(const AdvisorInput &input) {
    QJsonObject category{{"type", "string"}};
    QJsonArray names;
    for (const AdvisorCategory &c : input.categories) names.append(c.name);
    if (!names.isEmpty()) category.insert("enum", names);
    const QJsonObject recommendation{
        {"type", "object"},
        {"properties", QJsonObject{{"category", category},
                                   {"amount", QJsonObject{{"type", "number"}}},
                                   {"reason", QJsonObject{{"type", "string"}}}}},
        {"required", QJsonArray{"category", "amount", "reason"}},
        {"additionalProperties", false}};
    return QJsonObject{
        {"type", "object"},
        {"properties", QJsonObject{{"summary", QJsonObject{{"type", "string"}}},
                                   {"recommendations", QJsonObject{{"type", "array"}, {"items", recommendation}}},
                                   {"week_left", QJsonObject{{"type", "number"}}}}},
        {"required", QJsonArray{"summary", "recommendations", "week_left"}},
        {"additionalProperties", false}};
}

std::optional<SpendingPlan> fail(QString *error, const char *sentence) {
    if (error) *error = QString::fromUtf8(sentence);
    return std::nullopt;
}

qint64 centsOf(double dollars) { return qRound64(dollars * 100); }

// The plan JSON in the first text block, or nothing when there is none or it isn't an object.
std::optional<QJsonObject> planObject(const QJsonArray &content) {
    for (const QJsonValue &block : content) {
        const QJsonObject object = block.toObject();
        if (object.value("type").toString() != QLatin1String("text")) continue;
        const QJsonDocument plan = QJsonDocument::fromJson(object.value("text").toString().toUtf8());
        if (!plan.isObject()) return std::nullopt;
        return plan.object();
    }
    return std::nullopt;
}
}  // namespace

namespace SpendingAdvisor {

QString model() { return QStringLiteral("claude-sonnet-5-5"); }

QByteArray requestBody(const AdvisorInput &input) {
    const QJsonObject body{
        {"model", model()},
        {"max_tokens", 16000},
        {"system", QString::fromUtf8(kSystemPrompt)},
        {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", QString::fromUtf8(userText(input))}}}},
        {"output_config",
         QJsonObject{{"effort", "medium"},
                     {"format", QJsonObject{{"type", "json_schema"}, {"schema", outputSchema(input)}}}}},
        {"fallbacks", "default"}};
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

std::optional<SpendingPlan> parseResponse(const QByteArray &responseBody, const AdvisorInput &input,
                                          QString *error) {
    const QJsonDocument doc = QJsonDocument::fromJson(responseBody);
    if (!doc.isObject()) return fail(error, kCouldntRead);
    const QJsonObject reply = doc.object();
    const QString stopReason = reply.value("stop_reason").toString();
    if (stopReason == QLatin1String("refusal")) return fail(error, kRefusal);
    if (stopReason == QLatin1String("max_tokens")) return fail(error, kCutOff);
    if (!reply.value("content").isArray()) return fail(error, kCouldntRead);
    const std::optional<QJsonObject> plan = planObject(reply.value("content").toArray());
    if (!plan || !plan->value("summary").isString() || !plan->value("recommendations").isArray() ||
        !plan->value("week_left").isDouble())
        return fail(error, kCouldntRead);

    SpendingPlan result;
    result.summary = plan->value("summary").toString().trimmed();
    result.weekLeftCents = centsOf(plan->value("week_left").toDouble());
    const QJsonArray recommendations = plan->value("recommendations").toArray();
    if (result.summary.isEmpty() || recommendations.isEmpty() || recommendations.size() > kMaxRecommendations)
        return fail(error, kEmptyPlan);

    QSet<QString> known;
    for (const AdvisorCategory &c : input.categories) known.insert(c.name);
    QSet<QString> seen;
    qint64 totalCents = 0;
    for (const QJsonValue &value : recommendations) {
        const QJsonObject item = value.toObject();
        if (!item.value("category").isString() || !item.value("amount").isDouble() ||
            !item.value("reason").isString())
            return fail(error, kCouldntRead);
        PlanRecommendation recommendation;
        recommendation.category = item.value("category").toString();
        recommendation.amountCents = centsOf(item.value("amount").toDouble());
        recommendation.reason = item.value("reason").toString().trimmed();
        if (!known.contains(recommendation.category) || seen.contains(recommendation.category))
            return fail(error, kUnknownCategory);
        if (recommendation.amountCents < 0) return fail(error, kNegative);
        seen.insert(recommendation.category);
        totalCents += recommendation.amountCents;
        result.recommendations.append(recommendation);
    }
    if (result.weekLeftCents < 0) return fail(error, kNegative);
    const qint64 available = availableCents(input);
    if (available >= 0 && totalCents > available) return fail(error, kTooMuch);
    return result;
}

qint64 availableCents(const AdvisorInput &input) {
    return input.moneyCents < 0 ? -1 : input.moneyCents - input.billsCents;
}

}  // namespace SpendingAdvisor
