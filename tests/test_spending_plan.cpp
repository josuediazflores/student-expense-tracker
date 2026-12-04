// The AI spending plan, core side: SpendingAdvisor::requestBody / parseResponse / availableCents,
// BudgetController::spendingPlanInput and BudgetController::applySpendingPlan. Written from
// docs/plans/ai-plan.md "Interfaces" before the code exists. Every case that needs "today" passes
// Thursday 2026-12-03, so nothing depends on the real calendar. No network: responses are
// canned Messages API bodies.
#include "doctest.h"

#include "BudgetController.h"
#include "BudgetDisplay.h"
#include "BudgetModel.h"
#include "CategoryRules.h"
#include "SpendingAdvisor.h"
#include "persistence_test_support.h"

#include <QByteArray>
#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

using namespace persistence_test;

namespace {
const QDate kToday(2026, 12, 3);  // a Thursday
const QDate kDec1(2026, 12, 1);
const QDate kDec31(2026, 12, 31);

QString S(const char *text) { return QString::fromUtf8(text); }

// ---- Advisor helpers -------------------------------------------------------------------------

// Money $1,000.00, bills $200.00, so $800.00 (80000 cents) is available to budget.
AdvisorInput sampleInput(qint64 moneyCents = 100000) {
    AdvisorInput input;
    input.period = BudgetPeriodKind::Monthly;
    input.periodLabel = S("December 2026");
    input.moneyCents = moneyCents;
    input.billsCents = 20000;
    input.daysLeft = 29;
    for (const char *name : {"Groceries", "Dining out", "Transport"}) {
        AdvisorCategory c;
        c.name = S(name);
        input.categories.append(c);
    }
    return input;
}

QJsonObject rec(const char *category, double amount, const char *reason = "A fair share.") {
    return QJsonObject{{"category", S(category)}, {"amount", amount}, {"reason", S(reason)}};
}

QString planJson(const QJsonArray &recs, double weekLeft = 55.5, const QString &summary = S("Spend less on eating out.")) {
    const QJsonObject plan{{"summary", summary}, {"recommendations", recs}, {"week_left", weekLeft}};
    return QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact));
}

// A Messages API response: a thinking block, then the text block holding the plan.
QByteArray response(const QString &planText, const char *stopReason = "end_turn") {
    const QJsonObject body{
        {"id", "msg_test"},
        {"type", "message"},
        {"role", "assistant"},
        {"stop_reason", S(stopReason)},
        {"content", QJsonArray{QJsonObject{{"type", "thinking"}, {"thinking", "Let me work it out."}},
                               QJsonObject{{"type", "text"}, {"text", planText}}}}};
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QByteArray goodResponse() {
    return response(planJson(QJsonArray{rec("Groceries", 180.25), rec("Dining out", 60), rec("Transport", 40)}));
}

// Parses and returns the error sentence ("" when it parsed). Fails the case when the result and
// the error disagree.
QString parseError(const QByteArray &body, const AdvisorInput &input) {
    QString error;
    const std::optional<SpendingPlan> plan = SpendingAdvisor::parseResponse(body, input, &error);
    CHECK_FALSE(plan.has_value());
    CHECK_FALSE(error.isEmpty());
    return error;
}

AdvisorCategory &categoryIn(AdvisorInput &input, const char *name) {
    for (AdvisorCategory &c : input.categories)
        if (c.name == S(name)) return c;
    FAIL("no such category in the input: " << name);
    return input.categories[0];
}

QJsonObject parseBody(const QByteArray &body) {
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseErr);
    REQUIRE(parseErr.error == QJsonParseError::NoError);
    REQUIRE(doc.isObject());
    return doc.object();
}

const QString kCouldntRead = S("Claude sent a reply the app couldn't read. Try again.");
const QString kRefusal = S("Claude declined to make a plan this time. Try again later.");
const QString kCutOff = S("Claude's reply was cut off. Try again.");
const QString kEmptyPlan = S("Claude's plan was empty. Try again.");
const QString kUnknownCategory = S("Claude suggested a category the app doesn't have. Try again.");
const QString kNegative = S("Claude suggested a negative amount. Try again.");
const QString kTooMuch = S("Claude's plan spends more than the money you have. Try again.");
const QString kBelowSpent = S("Claude suggested a budget below what you've already spent. Try again.");

// ---- Controller helpers ----------------------------------------------------------------------

struct World {
    BudgetModel model;
    BudgetController controller{model};
    FakeDisplay display;
    World() { controller.setDisplay(&display); }

    void budget(const char *category, qint64 cents, const QDate &start = kDec1, const QDate &end = kDec31) {
        QString error;
        REQUIRE_MESSAGE(model.addBudget({S(category), cents, start, end}, &error), error.toStdString());
    }
    void spend(const char *amount, const char *category, const QDate &date) {
        QString error;
        REQUIRE_MESSAGE(model.addExpense(S(amount), date, S(category), &error), error.toStdString());
    }
    void money(qint64 cents, qint64 billCents = 0) {
        IncomePlan plan;
        plan.monthlyMoneyCents = cents;
        if (billCents > 0) {
            FixedBill bill;
            bill.name = S("Rent");
            bill.amountCents = billCents;
            plan.bills.append(bill);
        }
        QString error;
        REQUIRE_MESSAGE(model.setIncomePlan(plan, &error), error.toStdString());
    }
    const AdvisorCategory *category(const AdvisorInput &input, const char *name) const {
        for (const AdvisorCategory &c : input.categories)
            if (c.name == S(name)) return &input.categories.at(&c - input.categories.constData());
        return nullptr;
    }
    // The December screen's row for a category, or nullptr.
    std::optional<BudgetMonthRow> row(const char *category) const {
        const BudgetMonthScreen screen = controller.budgetMonthScreen(2026, 12, kToday);
        for (const BudgetMonthRow &r : screen.categories)
            if (r.category == S(category)) return r;
        return std::nullopt;
    }
};

SpendingPlan planOf(std::initializer_list<std::pair<const char *, qint64>> items) {
    SpendingPlan plan;
    plan.summary = S("A plan.");
    plan.weekLeftCents = 5000;
    for (const auto &item : items) {
        PlanRecommendation r;
        r.category = S(item.first);
        r.amountCents = item.second;
        r.reason = S("Because.");
        plan.recommendations.append(r);
    }
    return plan;
}
}  // namespace

// ---- Request body ----------------------------------------------------------------------------

TEST_CASE("spending plan request leaves out names notes and tags") {
    World w;
    // The only expense, so it is shown row 0; the last overload sets the note too.
    REQUIRE(w.controller.addExpense(S("12.50"), QDate(2026, 12, 2), S("Groceries"), {S("roommate-secret")},
                                    S("Blue Bottle Coffee")));
    REQUIRE(w.controller.updateExpense(0, S("12.50"), QDate(2026, 12, 2), S("Groceries"),
                                       {S("roommate-secret")}, S("Blue Bottle Coffee"),
                                       S("birthday gift for Sam")));
    REQUIRE(w.model.expenses().size() == 1);
    REQUIRE(w.model.expenses().at(0).note == S("birthday gift for Sam"));
    REQUIRE(w.model.expenses().at(0).name == S("Blue Bottle Coffee"));
    w.budget("Groceries", 30000);
    w.money(200000, 65000);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);
    const QByteArray body = SpendingAdvisor::requestBody(input);

    CHECK_FALSE(body.contains("Blue Bottle Coffee"));
    CHECK_FALSE(body.contains("Blue Bottle"));
    CHECK_FALSE(body.contains("birthday gift for Sam"));
    CHECK_FALSE(body.contains("birthday"));
    CHECK_FALSE(body.contains("roommate-secret"));
    CHECK_FALSE(body.contains("roommate"));
    CHECK(body.contains("Groceries"));
    CHECK(body.contains("claude-sonnet-5-5"));
    CHECK(SpendingAdvisor::model() == S("claude-sonnet-5-5"));

    const QJsonObject json = parseBody(body);
    CHECK(json.value("model").toString() == S("claude-sonnet-5-5"));
    const QJsonObject format = json.value("output_config").toObject().value("format").toObject();
    CHECK(format.value("type").toString() == S("json_schema"));
    CHECK_FALSE(json.contains("temperature"));
    CHECK_FALSE(json.contains("top_p"));
    CHECK_FALSE(json.contains("top_k"));
    CHECK_FALSE(json.contains("thinking"));
    CHECK_FALSE(body.contains("temperature"));
}

TEST_CASE("spending plan request is a Messages request with the effort schema and fallbacks") {
    const QJsonObject json = parseBody(SpendingAdvisor::requestBody(sampleInput()));
    CHECK(json.value("max_tokens").toInt() == 16000);
    CHECK(json.value("fallbacks").toString() == S("default"));
    CHECK(json.value("output_config").toObject().value("effort").toString() == S("medium"));
    CHECK_FALSE(json.value("system").toString().isEmpty());
    const QJsonArray messages = json.value("messages").toArray();
    REQUIRE(messages.size() == 1);
    CHECK(messages.at(0).toObject().value("role").toString() == S("user"));
}

TEST_CASE("spending plan request schema locks the category names and every object") {
    const QJsonObject json = parseBody(SpendingAdvisor::requestBody(sampleInput()));
    const QJsonObject schema =
        json.value("output_config").toObject().value("format").toObject().value("schema").toObject();
    CHECK(schema.value("additionalProperties").toBool(true) == false);
    const QJsonObject props = schema.value("properties").toObject();
    CHECK(props.contains("summary"));
    CHECK(props.contains("recommendations"));
    CHECK(props.contains("week_left"));
    const QJsonObject item = props.value("recommendations").toObject().value("items").toObject();
    CHECK(item.value("additionalProperties").toBool(true) == false);
    const QJsonArray allowed = item.value("properties").toObject().value("category").toObject().value("enum").toArray();
    QStringList names;
    for (const QJsonValue &v : allowed) names.append(v.toString());
    CHECK(names == QStringList{S("Groceries"), S("Dining out"), S("Transport")});
    // The API rejects numeric constraints in a schema.
    const QByteArray compact = QJsonDocument(schema).toJson(QJsonDocument::Compact);
    CHECK_FALSE(compact.contains("\"minimum\""));
    CHECK_FALSE(compact.contains("\"maximum\""));
    CHECK_FALSE(compact.contains("\"minItems\""));
}

TEST_CASE("spending plan request with no categories is still valid JSON and its reply is rejected as empty") {
    AdvisorInput empty;
    empty.periodLabel = S("December 2026");
    const QByteArray body = SpendingAdvisor::requestBody(empty);
    const QJsonObject json = parseBody(body);
    CHECK(json.value("model").toString() == S("claude-sonnet-5-5"));
    CHECK(parseError(response(planJson(QJsonArray{})), empty) == kEmptyPlan);
}

TEST_CASE("spending plan request carries the aggregates") {
    World w;
    w.budget("Groceries", 30000);
    // Last three full months before December: Sep $90.00, Oct $30.00, Nov $60.00 -> $60.00 a month.
    w.spend("90.00", "Groceries", QDate(2026, 9, 14));
    w.spend("30.00", "Groceries", QDate(2026, 10, 2));
    w.spend("60.00", "Groceries", QDate(2026, 11, 30));
    // Outside the average: August, and December itself.
    w.spend("999.00", "Groceries", QDate(2026, 8, 31));
    w.spend("12.50", "Groceries", QDate(2026, 12, 2));
    w.spend("7.50", "Groceries", QDate(2026, 12, 3));
    w.spend("40.00", "Dining out", QDate(2026, 12, 1));
    w.money(200000, 65000);

    const AdvisorInput input = w.controller.spendingPlanInput(kToday);
    CHECK(input.period == BudgetPeriodKind::Monthly);
    CHECK(input.periodLabel == S("December 2026"));
    CHECK(input.moneyCents == 200000);
    CHECK(input.billsCents == 65000);
    CHECK(SpendingAdvisor::availableCents(input) == 135000);
    CHECK(input.daysLeft == 29);  // Dec 3 to Dec 31, counting today

    REQUIRE(input.categories.size() == ruleCategories().size());
    CHECK(input.categories.at(0).name == ruleCategories().at(0));  // app order

    const AdvisorCategory *groceries = w.category(input, "Groceries");
    REQUIRE(groceries != nullptr);
    CHECK(groceries->budgetCents == 30000);
    CHECK(groceries->spentCents == 2000);
    CHECK(groceries->averageCents == 6000);

    const AdvisorCategory *dining = w.category(input, "Dining out");
    REQUIRE(dining != nullptr);
    CHECK(dining->budgetCents == -1);  // no budget this period
    CHECK(dining->spentCents == 4000);
    CHECK(dining->averageCents == 0);
}

TEST_CASE("spending plan available money is money minus bills or -1 without money") {
    AdvisorInput input = sampleInput(100000);
    CHECK(SpendingAdvisor::availableCents(input) == 80000);
    input.moneyCents = -1;
    CHECK(SpendingAdvisor::availableCents(input) == -1);
}

TEST_CASE("spending plan available money is negative when bills exceed the money that is set") {
    AdvisorInput input = sampleInput(100000);
    input.billsCents = 150000;
    CHECK(SpendingAdvisor::availableCents(input) == -50000);
    input.billsCents = 100000;
    CHECK(SpendingAdvisor::availableCents(input) == 0);
    input.moneyCents = 0;  // $0.00 is a set amount, not "not set"
    input.billsCents = 5000;
    CHECK(SpendingAdvisor::availableCents(input) == -5000);
    input.moneyCents = -1;
    CHECK(SpendingAdvisor::availableCents(input) == -1);
}

TEST_CASE("spending plan request sends a negative available number, not null, when bills exceed money") {
    AdvisorInput input = sampleInput(100000);
    input.billsCents = 150000;
    const auto userData = [](const AdvisorInput &in) {
        const QJsonObject json = parseBody(SpendingAdvisor::requestBody(in));
        const QString content = json.value("messages").toArray().at(0).toObject().value("content").toString();
        return parseBody(content.toUtf8());
    };
    const QJsonObject negative = userData(input);
    REQUIRE(negative.contains("available"));
    CHECK_FALSE(negative.value("available").isNull());
    CHECK(negative.value("available").toDouble() == doctest::Approx(-500.0));

    input.billsCents = 100000;  // all of the money goes to bills: available is zero, still a number
    const QJsonObject zero = userData(input);
    CHECK_FALSE(zero.value("available").isNull());
    CHECK(zero.value("available").toDouble() == doctest::Approx(0.0));

    input.moneyCents = -1;  // money not set: available is null
    CHECK(userData(input).value("available").isNull());
}

// ---- Parsing ---------------------------------------------------------------------------------

TEST_CASE("spending plan parse happy path reads the text block after a thinking block") {
    QString error;
    const std::optional<SpendingPlan> plan =
        SpendingAdvisor::parseResponse(goodResponse(), sampleInput(), &error);
    REQUIRE_MESSAGE(plan.has_value(), error.toStdString());
    CHECK(plan->summary == S("Spend less on eating out."));
    REQUIRE(plan->recommendations.size() == 3);
    CHECK(plan->recommendations.at(0).category == S("Groceries"));
    CHECK(plan->recommendations.at(0).amountCents == 18025);  // 180.25 dollars
    CHECK(plan->recommendations.at(0).reason == S("A fair share."));
    CHECK(plan->recommendations.at(1).category == S("Dining out"));
    CHECK(plan->recommendations.at(1).amountCents == 6000);
    CHECK(plan->recommendations.at(2).amountCents == 4000);
    CHECK(plan->weekLeftCents == 5550);  // 55.5 dollars
}

TEST_CASE("spending plan parse skips a fallback block and takes the first text block") {
    const QJsonObject body{
        {"stop_reason", "end_turn"},
        {"content", QJsonArray{QJsonObject{{"type", "thinking"}, {"thinking", "..."}},
                               QJsonObject{{"type", "fallback"}},
                               QJsonObject{{"type", "text"}, {"text", planJson(QJsonArray{rec("Groceries", 10)})}}}}};
    QString error;
    const auto plan = SpendingAdvisor::parseResponse(QJsonDocument(body).toJson(), sampleInput(), &error);
    REQUIRE_MESSAGE(plan.has_value(), error.toStdString());
    CHECK(plan->recommendations.size() == 1);
}

TEST_CASE("spending plan parse accepts a total exactly equal to the money available") {
    const QByteArray body = response(planJson(QJsonArray{rec("Groceries", 500), rec("Dining out", 300)}));
    QString error;
    const auto plan = SpendingAdvisor::parseResponse(body, sampleInput(), &error);  // 80000 available
    CHECK_MESSAGE(plan.has_value(), error.toStdString());
}

TEST_CASE("spending plan parse rejects a body that is not JSON") {
    CHECK(parseError("this is not json", sampleInput()) == kCouldntRead);
    CHECK(parseError("", sampleInput()) == kCouldntRead);
}

TEST_CASE("spending plan parse rejects a reply with no content array or no text block") {
    CHECK(parseError("{\"stop_reason\":\"end_turn\"}", sampleInput()) == kCouldntRead);
    const QJsonObject onlyThinking{{"stop_reason", "end_turn"},
                                   {"content", QJsonArray{QJsonObject{{"type", "thinking"}, {"thinking", "..."}}}}};
    CHECK(parseError(QJsonDocument(onlyThinking).toJson(), sampleInput()) == kCouldntRead);
}

TEST_CASE("spending plan parse rejects text that is not plan JSON") {
    CHECK(parseError(response(S("Here is your plan: spend less.")), sampleInput()) == kCouldntRead);
}

TEST_CASE("spending plan parse rejects a refusal and a cut-off reply") {
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 10)}), "refusal"), sampleInput()) == kRefusal);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 10)}), "max_tokens"), sampleInput()) == kCutOff);
}

TEST_CASE("spending plan parse rejects a negative amount or a negative week left") {
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", -5)})), sampleInput()) == kNegative);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 5)}, -1.0)), sampleInput()) == kNegative);
}

TEST_CASE("spending plan parse rejects an unknown or repeated category") {
    CHECK(parseError(response(planJson(QJsonArray{rec("Yachts", 5)})), sampleInput()) == kUnknownCategory);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 5), rec("Groceries", 6)})), sampleInput()) ==
          kUnknownCategory);
}

TEST_CASE("spending plan parse rejects a plan that spends more than the money available") {
    // 80000 cents available; 500 + 300.01 dollars is a cent over.
    const QByteArray body = response(planJson(QJsonArray{rec("Groceries", 500), rec("Dining out", 300.01)}));
    CHECK(parseError(body, sampleInput()) == kTooMuch);
}

TEST_CASE("spending plan parse rejects an empty summary, no recommendations or more than five") {
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 5)}, 10, QString())), sampleInput()) == kEmptyPlan);
    CHECK(parseError(response(planJson(QJsonArray{})), sampleInput()) == kEmptyPlan);

    AdvisorInput many = sampleInput();
    QJsonArray six;
    for (const char *name : {"A", "B", "C", "D", "E", "F"}) {
        AdvisorCategory c;
        c.name = S(name);
        many.categories.append(c);
        six.append(rec(name, 1));
    }
    CHECK(parseError(response(planJson(six)), many) == kEmptyPlan);
}

TEST_CASE("spending plan parse skips the total check when money is not set") {
    AdvisorInput input = sampleInput(-1);
    REQUIRE(SpendingAdvisor::availableCents(input) == -1);
    const QByteArray body = response(planJson(QJsonArray{rec("Groceries", 99999), rec("Dining out", 99999)}));
    QString error;
    const auto plan = SpendingAdvisor::parseResponse(body, input, &error);
    REQUIRE_MESSAGE(plan.has_value(), error.toStdString());
    CHECK(plan->recommendations.at(0).amountCents == 9999900);
}

TEST_CASE("spending plan parse counts budgets Claude left alone toward the total") {
    AdvisorInput input = sampleInput();  // 80000 available
    categoryIn(input, "Groceries").budgetCents = 30000;  // not recommended: still spends $300.00
    categoryIn(input, "Dining out").budgetCents = -1;    // no budget: counts nothing
    categoryIn(input, "Transport").budgetCents = 0;      // $0.00 budget: counts nothing

    // 500.00 + 300.00 = exactly the money available: accepted.
    QString error;
    const auto fits =
        SpendingAdvisor::parseResponse(response(planJson(QJsonArray{rec("Dining out", 500)})), input, &error);
    CHECK_MESSAGE(fits.has_value(), error.toStdString());

    // One cent more is rejected.
    CHECK(parseError(response(planJson(QJsonArray{rec("Dining out", 500.01)})), input) == kTooMuch);
}

TEST_CASE("spending plan parse does not count the old budget of a category Claude recommends") {
    AdvisorInput input = sampleInput();  // 80000 available
    categoryIn(input, "Groceries").budgetCents = 70000;
    categoryIn(input, "Dining out").budgetCents = 5000;  // left alone: counts $50.00
    // Groceries' old 700.00 is replaced, so 750.00 + Dining out's 50.00 = 800.00 exactly.
    QString error;
    const auto plan =
        SpendingAdvisor::parseResponse(response(planJson(QJsonArray{rec("Groceries", 750)})), input, &error);
    CHECK_MESSAGE(plan.has_value(), error.toStdString());
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 750.01)})), input) == kTooMuch);
}

TEST_CASE("spending plan parse skips budgets left alone when money is not set") {
    AdvisorInput input = sampleInput(-1);
    categoryIn(input, "Groceries").budgetCents = 99999999;
    QString error;
    const auto plan =
        SpendingAdvisor::parseResponse(response(planJson(QJsonArray{rec("Dining out", 99999)})), input, &error);
    CHECK_MESSAGE(plan.has_value(), error.toStdString());
}

TEST_CASE("spending plan parse rejects any plan whose total is over what is available when bills exceed money") {
    AdvisorInput input = sampleInput(100000);
    input.billsCents = 150000;  // available is -50000
    REQUIRE(SpendingAdvisor::availableCents(input) == -50000);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 1)})), input) == kTooMuch);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 0)})), input) == kTooMuch);  // 0 > -500.00
}

TEST_CASE("spending plan parse rejects any money for a plan when nothing is available") {
    AdvisorInput input = sampleInput(100000);
    input.billsCents = 100000;  // available is exactly 0
    REQUIRE(SpendingAdvisor::availableCents(input) == 0);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 0.01)})), input) == kTooMuch);
}

TEST_CASE("spending plan parse rejects an amount below what the category has already spent") {
    AdvisorInput input = sampleInput();
    categoryIn(input, "Groceries").spentCents = 5000;
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 49.99)})), input) == kBelowSpent);
    CHECK(parseError(response(planJson(QJsonArray{rec("Dining out", 10), rec("Groceries", 0)})), input) ==
          kBelowSpent);

    // Exactly what was spent is fine, and so is a category with nothing spent.
    QString error;
    const auto plan = SpendingAdvisor::parseResponse(
        response(planJson(QJsonArray{rec("Groceries", 50), rec("Dining out", 0)})), input, &error);
    CHECK_MESSAGE(plan.has_value(), error.toStdString());
}

TEST_CASE("spending plan parse rejects an absurd amount without crashing") {
    const AdvisorInput unset = sampleInput(-1);  // money not set, so only the number itself can be wrong
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 1e300)})), unset) == kCouldntRead);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 1000000001.0)})), unset) == kCouldntRead);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 1e300)})), sampleInput()) == kCouldntRead);
}

TEST_CASE("spending plan parse rejects an absurd week left without crashing") {
    const AdvisorInput unset = sampleInput(-1);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 10)}, 1e300)), unset) == kCouldntRead);
    CHECK(parseError(response(planJson(QJsonArray{rec("Groceries", 10)}, 1000000001.0)), unset) == kCouldntRead);
}

TEST_CASE("spending plan parse accepts a large amount up to one billion dollars") {
    const AdvisorInput unset = sampleInput(-1);
    QString error;
    const auto plan = SpendingAdvisor::parseResponse(
        response(planJson(QJsonArray{rec("Groceries", 1000000000.0)}, 1000000000.0)), unset, &error);
    REQUIRE_MESSAGE(plan.has_value(), error.toStdString());
    CHECK(plan->recommendations.at(0).amountCents == 100000000000LL);
}

TEST_CASE("spending plan parse accepts a null error pointer on failure") {
    const auto plan = SpendingAdvisor::parseResponse("nope", sampleInput(), nullptr);
    CHECK_FALSE(plan.has_value());
}

// ---- Apply -----------------------------------------------------------------------------------

TEST_CASE("apply spending plan updates this month's budget and creates a new one") {
    World w;
    w.budget("Groceries", 10000);  // exactly December
    const SpendingPlan plan = planOf({{"Groceries", 18025}, {"Dining out", 5000}});

    CHECK(w.controller.applySpendingPlan(plan, kToday) == 2);

    const auto groceries = w.row("Groceries");
    REQUIRE(groceries.has_value());
    CHECK(groceries->budgeted == S("$180.25"));
    const auto dining = w.row("Dining out");
    REQUIRE(dining.has_value());
    CHECK(dining->budgeted == S("$50.00"));
    // The existing budget was updated, not duplicated.
    int groceriesBudgets = 0;
    for (const Budget &b : w.model.budgets())
        if (b.category == S("Groceries")) ++groceriesBudgets;
    CHECK(groceriesBudgets == 1);
    // The new budget covers exactly December.
    bool foundDining = false;
    for (const Budget &b : w.model.budgets()) {
        if (b.category != S("Dining out")) continue;
        foundDining = true;
        CHECK(b.amountCents == 5000);
        CHECK(b.startDate == kDec1);
        CHECK(b.endDate == kDec31);
    }
    CHECK(foundDining);
}

TEST_CASE("apply spending plan stops at the first change that asks a question") {
    World w;
    // Groceries already has a budget that overlaps December without being exactly December, so
    // creating this month's Groceries budget clashes and the controller asks what to do.
    w.budget("Groceries", 10000, QDate(2026, 11, 15), QDate(2027, 1, 14));
    const SpendingPlan plan = planOf({{"Dining out", 5000}, {"Groceries", 18000}, {"Transport", 4000}});

    CHECK(w.controller.applySpendingPlan(plan, kToday) == 1);  // Dining out only

    CHECK(w.row("Dining out").has_value());
    CHECK_FALSE(w.row("Transport").has_value());  // never reached
    CHECK(w.display.conflicts.size() == 1);       // the clash question was asked
    for (const Budget &b : w.model.budgets())
        if (b.category == S("Groceries")) CHECK(b.amountCents == 10000);  // untouched
}

TEST_CASE("apply spending plan with no recommendations sets nothing") {
    World w;
    w.budget("Groceries", 10000);
    SpendingPlan plan;
    plan.summary = S("Nothing to do.");
    CHECK(w.controller.applySpendingPlan(plan, kToday) == 0);
    CHECK(w.model.budgets().size() == 1);
    CHECK(w.model.budgets().at(0).amountCents == 10000);
}

TEST_CASE("apply spending plan lowers budgets before raising others so monthly money is never exceeded") {
    World w;
    w.money(100000);  // $1,000.00 a month, no bills
    w.budget("Groceries", 60000);
    w.budget("Dining out", 40000);  // $1,000.00 budgeted: all of the money
    // The plan lists the raise first. Raising Groceries to 800.00 before lowering Dining out
    // would be $1,200.00 for a moment; the finished plan is $1,000.00.
    const SpendingPlan plan = planOf({{"Groceries", 80000}, {"Dining out", 20000}});

    CHECK(w.controller.applySpendingPlan(plan, kToday) == 2);

    CHECK(w.display.decisions.empty());
    CHECK(w.display.conflicts.empty());
    const auto groceries = w.row("Groceries");
    REQUIRE(groceries.has_value());
    CHECK(groceries->budgeted == S("$800.00"));
    const auto dining = w.row("Dining out");
    REQUIRE(dining.has_value());
    CHECK(dining->budgeted == S("$200.00"));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));  // no question is pending
}

TEST_CASE("apply spending plan lowers budgets before creating new ones so monthly money is never exceeded") {
    World w;
    w.money(100000);
    w.budget("Groceries", 50000);
    w.budget("Dining out", 40000);  // $900.00 budgeted
    // A new Transport budget of 300.00 first would be $1,200.00; lowering Dining out first fits.
    const SpendingPlan plan = planOf({{"Transport", 30000}, {"Dining out", 20000}});

    CHECK(w.controller.applySpendingPlan(plan, kToday) == 2);

    CHECK(w.display.decisions.empty());
    const auto transport = w.row("Transport");
    REQUIRE(transport.has_value());
    CHECK(transport->budgeted == S("$300.00"));
    const auto dining = w.row("Dining out");
    REQUIRE(dining.has_value());
    CHECK(dining->budgeted == S("$200.00"));
    CHECK_FALSE(w.controller.resolveDecision(DecisionChoice::Left));  // no question is pending
}
