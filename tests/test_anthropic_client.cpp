// The Anthropic client: what it posts, how it maps replies to plain sentences, and cancel. Written
// from docs/plans/ai-plan.md "AnthropicClient.h" before the code exists. A FakeTransport stands in
// for the network, so nothing leaves the machine. ApiKeyStore is not tested here: it reads the real
// environment and QSettings.
#include "doctest.h"

#include "AnthropicClient.h"

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>
#include <memory>

namespace {
QString S(const char *text) { return QString::fromUtf8(text); }

// Records the one POST and holds its done callback until the test delivers a reply.
struct FakeTransport : AiTransport {
    int posts = 0;
    int cancels = 0;
    QUrl url;
    QVector<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;
    int timeoutMs = 0;
    std::function<void(AiReply)> done;

    void post(const QUrl &u, const QVector<QPair<QByteArray, QByteArray>> &h, const QByteArray &b, int t,
              std::function<void(AiReply)> d) override {
        ++posts;
        url = u;
        headers = h;
        body = b;
        timeoutMs = t;
        done = std::move(d);
    }
    void cancel() override { ++cancels; }

    QByteArray header(const char *name) const {
        for (const auto &pair : headers)
            if (pair.first.toLower() == QByteArray(name).toLower()) return pair.second;
        return {};
    }
    bool hasHeader(const char *name) const {
        for (const auto &pair : headers)
            if (pair.first.toLower() == QByteArray(name).toLower()) return true;
        return false;
    }
};

// The client owns its transport, so tests keep a raw pointer to read it.
struct Fixture {
    FakeTransport *transport = nullptr;
    std::unique_ptr<AnthropicClient> client;
    Fixture() {
        auto fake = std::make_unique<FakeTransport>();
        transport = fake.get();
        client = std::make_unique<AnthropicClient>(std::move(fake));
    }
};

AiReply httpReply(int status, const QByteArray &body = "{}") {
    AiReply reply;
    reply.httpStatus = status;
    reply.body = body;
    return reply;
}

AiReply failedReply(AiReply::Failure failure) {
    AiReply reply;
    reply.failure = failure;
    return reply;
}

const QString kNoKey = S("Add your Anthropic API key to get a plan.");
}  // namespace

TEST_CASE("anthropic client posts the request to the Messages endpoint with the four headers") {
    Fixture f;
    const QByteArray body = "{\"model\":\"claude-sonnet-5-5\",\"messages\":[]}";
    f.client->requestPlan(body, S("sk-ant-test-key-123"), [](PlanResult) {});

    REQUIRE(f.transport->posts == 1);
    CHECK(f.transport->url == QUrl("https://api.anthropic.com/v1/messages"));
    CHECK(f.transport->header("x-api-key") == QByteArray("sk-ant-test-key-123"));
    CHECK(f.transport->header("anthropic-version") == QByteArray("2026-10-21"));
    CHECK(f.transport->header("anthropic-beta") == QByteArray("server-side-fallback-2026-07-01"));
    CHECK(f.transport->header("content-type") == QByteArray("application/json"));
    CHECK(f.transport->timeoutMs == 60000);
    CHECK(AnthropicClient::kTimeoutMs == 60000);
}

TEST_CASE("anthropic client passes the body through unchanged and keeps the key out of it") {
    Fixture f;
    const QByteArray body = "{\"model\":\"claude-sonnet-5-5\",\"max_tokens\":16000}";
    f.client->requestPlan(body, S("sk-ant-secret-xyz"), [](PlanResult) {});
    REQUIRE(f.transport->posts == 1);
    CHECK(f.transport->body == body);
    CHECK_FALSE(f.transport->body.contains("sk-ant-secret-xyz"));
    // The key is in the header and nowhere else.
    int headersWithKey = 0;
    for (const auto &pair : f.transport->headers)
        if (pair.second.contains("sk-ant-secret-xyz")) ++headersWithKey;
    CHECK(headersWithKey == 1);
    CHECK_FALSE(f.transport->url.toString().contains("sk-ant-secret-xyz"));
}

TEST_CASE("anthropic client never posts with an empty or whitespace-only key") {
    for (const QString &key : {QString(), S("   "), S(" \t\n ")}) {
        CAPTURE(key.toStdString());
        Fixture f;
        int calls = 0;
        PlanResult got;
        f.client->requestPlan("{}", key, [&](PlanResult r) {
            ++calls;
            got = r;
        });
        CHECK(f.transport->posts == 0);
        CHECK(calls == 1);
        CHECK_FALSE(got.ok);
        CHECK(got.error == kNoKey);
    }
}

TEST_CASE("anthropic error message maps each status and failure to one plain sentence") {
    CHECK(anthropicErrorMessage(httpReply(401)) ==
          S("Anthropic didn't accept this API key. Check it or paste a new one."));
    CHECK(anthropicErrorMessage(httpReply(403)) ==
          S("This API key isn't allowed to use Claude. Check it in the Anthropic Console."));
    CHECK(anthropicErrorMessage(httpReply(402)) ==
          S("Your Anthropic account needs billing set up before it can make a plan."));
    CHECK(anthropicErrorMessage(httpReply(429)) == S("Too many requests right now. Wait a minute and try again."));
    const QString busy = S("Claude is busy right now. Try again in a minute.");
    CHECK(anthropicErrorMessage(httpReply(500)) == busy);
    CHECK(anthropicErrorMessage(httpReply(503)) == busy);
    CHECK(anthropicErrorMessage(httpReply(529)) == busy);
    CHECK(anthropicErrorMessage(httpReply(599)) == busy);
    CHECK(anthropicErrorMessage(httpReply(400)) ==
          S("Anthropic couldn't make a plan from this request (error 400)."));
    CHECK(anthropicErrorMessage(httpReply(404)) ==
          S("Anthropic couldn't make a plan from this request (error 404)."));
    CHECK(anthropicErrorMessage(failedReply(AiReply::Failure::Network)) ==
          S("Can't reach Anthropic. Check your internet connection and try again."));
    CHECK(anthropicErrorMessage(failedReply(AiReply::Failure::Timeout)) ==
          S("Claude took too long to answer. Try again."));
}

TEST_CASE("anthropic error message is empty for a 2xx reply") {
    CHECK(anthropicErrorMessage(httpReply(200)).isEmpty());
    CHECK(anthropicErrorMessage(httpReply(204)).isEmpty());
}

TEST_CASE("anthropic client gives ok with the body for a 200 reply") {
    Fixture f;
    int calls = 0;
    PlanResult got;
    f.client->requestPlan("{}", S("key"), [&](PlanResult r) {
        ++calls;
        got = r;
    });
    REQUIRE(f.transport->done);
    f.transport->done(httpReply(200, "{\"content\":[]}"));
    CHECK(calls == 1);
    CHECK(got.ok);
    CHECK(got.body == QByteArray("{\"content\":[]}"));
}

TEST_CASE("anthropic client turns failed replies into a not-ok result with the sentence") {
    struct Case {
        AiReply reply;
        QString sentence;
    };
    const QVector<Case> cases = {
        {httpReply(401), S("Anthropic didn't accept this API key. Check it or paste a new one.")},
        {httpReply(529), S("Claude is busy right now. Try again in a minute.")},
        {failedReply(AiReply::Failure::Network), S("Can't reach Anthropic. Check your internet connection and try again.")},
        {failedReply(AiReply::Failure::Timeout), S("Claude took too long to answer. Try again.")},
    };
    for (const Case &c : cases) {
        Fixture f;
        PlanResult got;
        int calls = 0;
        f.client->requestPlan("{}", S("key"), [&](PlanResult r) {
            ++calls;
            got = r;
        });
        f.transport->done(c.reply);
        CHECK(calls == 1);
        CHECK_FALSE(got.ok);
        CHECK(got.error == c.sentence);
    }
}

TEST_CASE("anthropic client cancel drops the request and ignores a late reply") {
    Fixture f;
    int calls = 0;
    f.client->requestPlan("{}", S("key"), [&](PlanResult) { ++calls; });
    REQUIRE(f.transport->posts == 1);
    std::function<void(AiReply)> lateDone = f.transport->done;

    f.client->cancel();
    CHECK(f.transport->cancels == 1);

    lateDone(httpReply(200, "{}"));  // a reply that raced the cancel
    CHECK(calls == 0);
}
