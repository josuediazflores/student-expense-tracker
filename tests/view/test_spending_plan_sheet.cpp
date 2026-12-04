// The AI spending plan sheet, driven offscreen through the object names docs/plans/ai-plan.md
// promises. A FakeClient holds the request's done callback, a FakeKeys keeps the key in memory, so
// no network, QSettings or environment is touched. Never exec(); only show()/click()/processEvents.
// When SPENDING_PLAN_SHOTS names a directory, the last case also saves 390 px screenshots there.
#include "doctest.h"

#include "AnthropicClient.h"
#include "SpendingAdvisor.h"
#include "view/SpendingPlanSheet.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QWidget>

#include <functional>
#include <memory>

namespace {
using State = SpendingPlanSheet::State;

QString S(const char *text) { return QString::fromUtf8(text); }

struct FakeClient : PlanClient {
    int requests = 0;
    int cancels = 0;
    QByteArray body;
    QString key;
    std::function<void(PlanResult)> done;
    void requestPlan(const QByteArray &requestBody, const QString &apiKey,
                     std::function<void(PlanResult)> d) override {
        ++requests;
        body = requestBody;
        key = apiKey;
        done = std::move(d);
    }
    void cancel() override { ++cancels; }
};

struct FakeKeys : ApiKeyStore {
    QString stored;
    bool env = false;
    int saves = 0;
    int removes = 0;
    QString key() const override { return stored; }
    bool fromEnvironment() const override { return env; }
    void save(const QString &k) override {
        stored = k.trimmed();
        ++saves;
    }
    void remove() override {
        stored.clear();
        ++removes;
    }
};

AdvisorInput sampleInput() {
    AdvisorInput input;
    input.periodLabel = S("December 2026");
    input.moneyCents = 100000;
    input.billsCents = 20000;
    input.daysLeft = 29;
    AdvisorCategory groceries;
    groceries.name = S("Groceries");
    groceries.budgetCents = 10000;
    AdvisorCategory dining;
    dining.name = S("Dining out");
    AdvisorCategory transport;
    transport.name = S("Transport");
    input.categories = {groceries, dining, transport};
    return input;
}

QJsonObject rec(const char *category, double amount, const char *reason) {
    return QJsonObject{{"category", S(category)}, {"amount", amount}, {"reason", S(reason)}};
}

// A Messages response whose text block holds a three-category plan.
QByteArray goodBody() {
    const QJsonObject plan{
        {"summary", "Spend less on eating out."},
        {"recommendations", QJsonArray{rec("Groceries", 180.25, "Your three month average."),
                                       rec("Dining out", 60, "Down from your average."),
                                       rec("Transport", 40, "Bus pass covers it.")}},
        {"week_left", 55.5}};
    const QJsonObject body{
        {"stop_reason", "end_turn"},
        {"content", QJsonArray{QJsonObject{{"type", "thinking"}, {"thinking", "..."}},
                               QJsonObject{{"type", "text"},
                                           {"text", QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact))}}}}};
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

PlanResult okResult(const QByteArray &body) {
    PlanResult r;
    r.ok = true;
    r.body = body;
    return r;
}

PlanResult errorResult(const QString &sentence) {
    PlanResult r;
    r.ok = false;
    r.error = sentence;
    return r;
}

struct Fixture {
    QWidget parent;
    FakeClient client;
    FakeKeys keys;
    int inputCalls = 0;
    int applyCalls = 0;
    SpendingPlan applied;
    int applyReturns = 3;
    std::unique_ptr<SpendingPlanSheet> sheet;

    explicit Fixture(const QString &savedKey = S("sk-ant-test"), bool dark = false) {
        keys.stored = savedKey;
        parent.resize(390, 844);
        parent.show();
        SpendingPlanSheetHooks hooks;
        hooks.input = [this] {
            ++inputCalls;
            return sampleInput();
        };
        hooks.apply = [this](const SpendingPlan &plan) {
            ++applyCalls;
            applied = plan;
            return applyReturns;
        };
        sheet = std::make_unique<SpendingPlanSheet>(&parent, client, keys, hooks);
        sheet->setDark(dark);
        sheet->show();
        QApplication::processEvents();
    }
    template <class T> T *child(const char *name) {
        T *c = sheet->findChild<T *>(name);
        REQUIRE_MESSAGE(c != nullptr, name);
        return c;
    }
    void click(const char *name) {
        child<QPushButton>(name)->click();
        QApplication::processEvents();
    }
    // Make my plan, then deliver this result.
    void getPlanAnd(const PlanResult &result) {
        click("planGet");
        REQUIRE(client.done);
        client.done(result);
        QApplication::processEvents();
    }
    QString allText() const {
        QString text;
        for (const QLabel *label : sheet->findChildren<QLabel *>())
            if (label->isVisibleTo(sheet.get())) text += label->text() + S("\n");
        return text;
    }
};
}  // namespace

TEST_CASE("spending plan sheet asks for a key first and moves to idle once it is saved") {
    Fixture f{QString()};
    CHECK(f.sheet->state() == State::NeedsKey);
    QLineEdit *field = f.child<QLineEdit>("planKeyField");
    CHECK(field->echoMode() == QLineEdit::Password);

    field->setText(S("sk-ant-pasted-key"));
    f.click("planSaveKey");

    CHECK(f.keys.saves == 1);
    CHECK(f.keys.stored == S("sk-ant-pasted-key"));
    CHECK(f.sheet->state() == State::Idle);
    CHECK(f.client.requests == 0);  // saving a key does not send anything
}

TEST_CASE("spending plan sheet opens idle when a key is already saved") {
    Fixture f;
    CHECK(f.sheet->state() == State::Idle);
    CHECK(f.child<QPushButton>("planGet")->isVisibleTo(f.sheet.get()));
    CHECK(f.client.requests == 0);
    CHECK(f.allText().contains("Sends category totals only"));
}

TEST_CASE("spending plan sheet shows loading and sends the request with the saved key") {
    Fixture f;
    f.click("planGet");

    CHECK(f.sheet->state() == State::Loading);
    CHECK(f.child<QWidget>("planSpinner")->isVisibleTo(f.sheet.get()));
    CHECK(f.child<QPushButton>("planCancel")->isVisibleTo(f.sheet.get()));
    CHECK(f.inputCalls >= 1);
    REQUIRE(f.client.requests == 1);
    CHECK(f.client.key == S("sk-ant-test"));
    CHECK(f.client.body.contains("Groceries"));
    CHECK(f.client.body.contains("claude-sonnet-5-5"));
}

TEST_CASE("spending plan sheet shows the summary, one row per recommendation and Apply for a good reply") {
    Fixture f;
    f.getPlanAnd(okResult(goodBody()));

    CHECK(f.sheet->state() == State::Result);
    CHECK(f.child<QLabel>("planSummary")->text() == S("Spend less on eating out."));
    const QList<QWidget *> rows = f.sheet->findChildren<QWidget *>("planRow");
    REQUIRE(rows.size() == 3);
    CHECK(f.child<QLabel>("planWeekLeft")->text().contains("$55.50"));
    CHECK(f.child<QPushButton>("planApply")->isVisibleTo(f.sheet.get()));
    CHECK_FALSE(f.child<QWidget>("planSpinner")->isVisibleTo(f.sheet.get()));

    // Amount first and large, then the category and its reason.
    const QList<QLabel *> labels = rows.at(0)->findChildren<QLabel *>();
    REQUIRE_FALSE(labels.isEmpty());
    CHECK(labels.first()->text() == S("$180.25"));
    QString rowText;
    for (const QLabel *label : labels) rowText += label->text() + S("\n");
    CHECK(rowText.contains("Groceries"));
    CHECK(rowText.contains("Your three month average."));
}

TEST_CASE("spending plan sheet shows the client's error sentence in the error view") {
    Fixture f;
    const QString sentence = S("Anthropic didn't accept this API key. Check it or paste a new one.");
    f.getPlanAnd(errorResult(sentence));

    CHECK(f.sheet->state() == State::Error);
    CHECK(f.child<QLabel>("planError")->text() == sentence);
    CHECK(f.sheet->findChildren<QWidget *>("planRow").isEmpty());
    // The student can try again.
    CHECK((f.sheet->findChild<QPushButton *>("planRetry") != nullptr ||
           f.child<QPushButton>("planGet")->isVisibleTo(f.sheet.get())));
}

TEST_CASE("spending plan sheet shows the couldn't-read sentence when the reply is not a plan") {
    Fixture f;
    f.getPlanAnd(okResult("this is not json"));

    CHECK(f.sheet->state() == State::Error);
    CHECK(f.child<QLabel>("planError")->text() ==
          S("Claude sent a reply the app couldn't read. Try again."));
}

TEST_CASE("spending plan sheet shows the plan's own sentence when the plan breaks a rule") {
    Fixture f;
    // $1,000.00 money minus $200.00 bills leaves $800.00; this plan asks for $900.00.
    const QJsonObject plan{{"summary", "Too much."},
                           {"recommendations", QJsonArray{rec("Groceries", 900, "Too big.")}},
                           {"week_left", 10}};
    const QJsonObject body{{"stop_reason", "end_turn"},
                           {"content", QJsonArray{QJsonObject{
                                           {"type", "text"},
                                           {"text", QString::fromUtf8(QJsonDocument(plan).toJson(QJsonDocument::Compact))}}}}};
    f.getPlanAnd(okResult(QJsonDocument(body).toJson(QJsonDocument::Compact)));

    CHECK(f.sheet->state() == State::Error);
    CHECK(f.child<QLabel>("planError")->text() ==
          S("Claude's plan spends more than the money you have. Try again."));
}

TEST_CASE("spending plan sheet confirms the changes before applying and then shows how many were set") {
    Fixture f;
    f.getPlanAnd(okResult(goodBody()));

    f.click("planApply");
    CHECK(f.sheet->state() == State::Confirm);
    CHECK(f.applyCalls == 0);  // nothing changes until the confirmation
    const QString text = f.allText();
    CHECK(text.contains("Groceries: $100.00 to $180.25"));
    CHECK(text.contains("Dining out: no budget to $60.00"));
    CHECK(text.contains("Transport: no budget to $40.00"));

    f.click("planConfirm");
    CHECK(f.applyCalls == 1);
    REQUIRE(f.applied.recommendations.size() == 3);
    CHECK(f.applied.recommendations.at(0).category == S("Groceries"));
    CHECK(f.applied.recommendations.at(0).amountCents == 18025);
    CHECK(f.applied.weekLeftCents == 5550);
    CHECK(f.sheet->state() == State::Applied);
    CHECK(f.allText().contains("Set 3 budgets."));
    CHECK(f.child<QPushButton>("planDone")->isVisibleTo(f.sheet.get()));
}

TEST_CASE("spending plan sheet going back from the confirmation applies nothing") {
    Fixture f;
    f.getPlanAnd(okResult(goodBody()));
    f.click("planApply");
    REQUIRE(f.sheet->state() == State::Confirm);

    f.click("planBack");
    CHECK(f.sheet->state() == State::Result);
    CHECK(f.applyCalls == 0);
}

TEST_CASE("spending plan sheet closing while loading cancels the request") {
    Fixture f;
    f.click("planGet");
    REQUIRE(f.sheet->state() == State::Loading);
    REQUIRE(f.client.cancels == 0);

    f.sheet->reject();
    CHECK(f.client.cancels == 1);
}

TEST_CASE("spending plan sheet the Cancel button while loading cancels the request") {
    Fixture f;
    f.click("planGet");
    f.click("planCancel");
    CHECK(f.client.cancels >= 1);
}

TEST_CASE("spending plan sheet closing when idle does not cancel anything") {
    Fixture f;
    f.sheet->reject();
    CHECK(f.client.cancels == 0);
}

TEST_CASE("spending plan sheet saves screenshots at 390 px wide when SPENDING_PLAN_SHOTS names a folder") {
    const QString dir = qEnvironmentVariable("SPENDING_PLAN_SHOTS");
    if (dir.isEmpty()) return;  // skipped silently
    REQUIRE(QDir().mkpath(dir));

    for (bool dark : {false, true}) {
        const QString theme = dark ? S("dark") : S("light");
        auto save = [&](Fixture &f, const char *view) {
            QApplication::processEvents();
            const QImage image = f.sheet->grab().toImage();
            CHECK(image.width() == 390);
            CHECK(image.save(QDir(dir).filePath(S(view) + S("-") + theme + S(".png"))));
        };
        {
            Fixture f(S("sk-ant-test"), dark);
            save(f, "idle");
        }
        {
            Fixture f(S("sk-ant-test"), dark);
            f.getPlanAnd(okResult(goodBody()));
            save(f, "result");
        }
        {
            Fixture f(S("sk-ant-test"), dark);
            f.getPlanAnd(errorResult(S("Can't reach Anthropic. Check your internet connection and try again.")));
            save(f, "error");
        }
    }
}
