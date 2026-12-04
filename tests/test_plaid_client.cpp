// The Plaid sandbox client against a fake transport: the three-call happy path, paging, not-ready
// retries, saved access token and cursor, key sources, the one-sentence errors and the saved
// settings. Built from docs/plans/plaid-import.md "Network client" and "Review Focus" 1 and 5.
// No network: the transport answers from a queue of PlaidReply. A saved access token is made by
// one real fetch, because PlaidSettings only reads the token.
#include "doctest.h"

#include "PlaidClient.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QString>
#include <QTemporaryDir>
#include <QVector>

#include <deque>
#include <functional>

namespace {
QString S(const char *text) { return QString::fromUtf8(text); }

struct Call {
    QString path;
    QJsonObject body;
    QString clientId, secret;
};

// Records every request and answers synchronously from the queue. An empty queue answers like a
// network that is down, so a client that asks too often fails loudly instead of hanging.
class FakeTransport : public PlaidTransport {
public:
    std::vector<Call> calls;
    std::deque<PlaidReply> replies;

    void post(const QString &path, const QJsonObject &body, const QString &clientId, const QString &secret,
              std::function<void(const PlaidReply &)> done) override {
        calls.push_back({path, body, clientId, secret});
        PlaidReply reply;
        reply.networkError = true;
        if (!replies.empty()) {
            reply = replies.front();
            replies.pop_front();
        }
        done(reply);
    }
    int count(const char *path) const {
        int n = 0;
        for (const Call &c : calls)
            if (c.path == S(path)) ++n;
        return n;
    }
    // The nth call (0-based) to this path.
    const Call &nth(const char *path, int n) const {
        int seen = 0;
        for (const Call &c : calls)
            if (c.path == S(path) && seen++ == n) return c;
        FAIL("no call " << n << " to " << path);
        return calls.front();
    }
};

PlaidReply json(const QJsonObject &o, int status = 200) {
    PlaidReply r;
    r.status = status;
    r.body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return r;
}
PlaidReply failure(int status, const char *code, const QString &message = {}) {
    return json(QJsonObject{{"error_type", "INVALID_REQUEST"},
                            {"error_code", S(code)},
                            {"error_message", message},
                            {"display_message", QJsonValue(QJsonValue::Null)}},
                status);
}
PlaidReply networkDown() {
    PlaidReply r;
    r.networkError = true;
    return r;
}
PlaidReply timedOut() {
    PlaidReply r;
    r.timedOut = true;
    return r;
}

PlaidReply publicToken() { return json(QJsonObject{{"public_token", "public-sandbox-abc"}}); }
PlaidReply exchanged() { return json(QJsonObject{{"access_token", "access-sandbox-xyz"}, {"item_id", "item-1"}}); }

QJsonObject txn(const char *id, const char *name, double amount) {
    return QJsonObject{{"transaction_id", S(id)}, {"date", "2026-11-28"}, {"name", S(name)},
                       {"merchant_name", QJsonValue(QJsonValue::Null)}, {"amount", amount}, {"pending", false}};
}

PlaidReply syncPage(const QJsonArray &added, const char *nextCursor, bool hasMore,
                    const char *status = "HISTORICAL_UPDATE_COMPLETE") {
    return json(QJsonObject{{"added", added},
                            {"modified", QJsonArray()},
                            {"removed", QJsonArray()},
                            {"next_cursor", S(nextCursor)},
                            {"has_more", hasMore},
                            {"transactions_update_status", S(status)}});
}

const char *kClientId = "client-id-1234";
const char *kSecret = "sekret-9876";

struct Rig {
    QTemporaryDir dir;
    QSettings settings{dir.filePath("plaid.ini"), QSettings::IniFormat};
    FakeTransport transport;
    PlaidClient client{transport, settings};

    Rig(bool withKeys = true) {
        qunsetenv("PLAID_CLIENT_ID");
        qunsetenv("PLAID_SECRET");
        client.setRetryDelays({0, 0, 0});
        if (withKeys) PlaidSettings::saveKeys(settings, S(kClientId), S(kSecret));
    }
    // Runs one fetch and waits (bounded) for its callback, pumping events for the retry delays.
    PlaidFetch fetch() {
        PlaidFetch result;
        bool finished = false;
        int calls = 0;
        client.fetch([&](const PlaidFetch &f) {
            result = f;
            finished = true;
            ++calls;
        });
        QElapsedTimer timer;
        timer.start();
        while (!finished && timer.elapsed() < 5000) QCoreApplication::processEvents();
        REQUIRE_MESSAGE(finished, "fetch never called done");
        QCoreApplication::processEvents();
        CHECK(calls == 1);
        return result;
    }
    // Queue the whole first-connection exchange, then the given sync replies.
    void queueConnect() {
        transport.replies.push_back(publicToken());
        transport.replies.push_back(exchanged());
    }
};
}  // namespace

TEST_CASE("Plaid client: the happy path creates a public token, exchanges it and syncs") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33), txn("t2", "Gym", 20.0)}, "cursor-1", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.size() == 2);
    CHECK(f.nextCursor == S("cursor-1"));

    REQUIRE(r.transport.calls.size() == 3);
    const Call &create = r.transport.calls[0];
    CHECK(create.path == S("/sandbox/public_token/create"));
    CHECK(create.body["institution_id"].toString() == S("ins_109508"));
    CHECK(create.body["initial_products"].toArray() == QJsonArray{S("transactions")});
    const Call &exchange = r.transport.calls[1];
    CHECK(exchange.path == S("/item/public_token/exchange"));
    CHECK(exchange.body["public_token"].toString() == S("public-sandbox-abc"));
    const Call &sync = r.transport.calls[2];
    CHECK(sync.path == S("/transactions/sync"));
    CHECK(sync.body["access_token"].toString() == S("access-sandbox-xyz"));
    CHECK_FALSE(sync.body.contains("cursor"));
    CHECK(sync.body["count"].toInt() == 500);
}

TEST_CASE("Plaid client: the keys reach every transport call") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    r.fetch();
    REQUIRE(r.transport.calls.size() == 3);
    for (const Call &c : r.transport.calls) {
        CHECK(c.clientId == S(kClientId));
        CHECK(c.secret == S(kSecret));
    }
}

TEST_CASE("Plaid client: the access token is saved and the cursor is returned but not saved") {
    Rig r;
    CHECK_FALSE(PlaidSettings::connected(r.settings));
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.nextCursor == S("cursor-1"));
    CHECK(PlaidSettings::connected(r.settings));
    CHECK(PlaidSettings::accessToken(r.settings) == S("access-sandbox-xyz"));
    CHECK(PlaidSettings::cursor(r.settings).isEmpty());
}

TEST_CASE("Plaid client: has_more pages are all collected and the second call sends the first cursor") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", true));
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t2", "Gym", 20.0)}, "cursor-2", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    REQUIRE(f.added.size() == 2);
    CHECK(f.added[0].toObject()["transaction_id"].toString() == S("t1"));
    CHECK(f.added[1].toObject()["transaction_id"].toString() == S("t2"));
    CHECK(f.nextCursor == S("cursor-2"));
    REQUIRE(r.transport.count("/transactions/sync") == 2);
    CHECK_FALSE(r.transport.nth("/transactions/sync", 0).body.contains("cursor"));
    CHECK(r.transport.nth("/transactions/sync", 1).body["cursor"].toString() == S("cursor-1"));
}

TEST_CASE("Plaid client: a NOT_READY sync is retried and then succeeds") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray(), "", false, "NOT_READY"));
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.size() == 1);
    CHECK(f.nextCursor == S("cursor-1"));
    REQUIRE(r.transport.count("/transactions/sync") == 2);
    CHECK_FALSE(r.transport.nth("/transactions/sync", 1).body.contains("cursor"));  // from the starting cursor
    CHECK(r.transport.count("/sandbox/public_token/create") == 1);                  // no second connection
}

TEST_CASE("Plaid client: a first sync with no added transactions counts as not ready and is retried") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray(), "", false, "INITIAL_UPDATE_COMPLETE"));
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.size() == 1);
    CHECK(r.transport.count("/transactions/sync") == 2);
}

TEST_CASE("Plaid client: not ready on every try ends with the not-ready sentence") {
    Rig r;
    r.queueConnect();
    for (int i = 0; i < 6; ++i) r.transport.replies.push_back(syncPage(QJsonArray(), "", false, "NOT_READY"));
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("The bank isn't ready yet. Try again in a minute."));
    CHECK(f.added.isEmpty());
    CHECK(r.transport.count("/transactions/sync") == 4);  // the first try and one retry per delay
    CHECK(PlaidSettings::cursor(r.settings).isEmpty());
}

TEST_CASE("Plaid client: no keys gives the add-keys sentence and sends no request") {
    Rig r(false);
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("Add your Plaid sandbox keys first."));
    CHECK(r.transport.calls.empty());
}

TEST_CASE("Plaid client: HTTP 400 INVALID_API_KEYS says Plaid didn't accept the keys") {
    Rig r;
    r.transport.replies.push_back(failure(400, "INVALID_API_KEYS", S("invalid client_id or secret provided")));
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("Plaid didn't accept those keys. Check the sandbox client ID and secret."));
    CHECK(r.transport.calls.size() == 1);
    CHECK_FALSE(PlaidSettings::connected(r.settings));
}

TEST_CASE("Plaid client: a network failure says Plaid could not be reached") {
    Rig r;
    r.transport.replies.push_back(networkDown());
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("Couldn't reach Plaid. Check your internet connection and try again."));
}

TEST_CASE("Plaid client: a timeout says Plaid took too long") {
    Rig r;
    r.transport.replies.push_back(timedOut());
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("Plaid took too long to answer. Try again in a minute."));
}

TEST_CASE("Plaid client: any other Plaid error names its code") {
    Rig r;
    r.transport.replies.push_back(failure(429, "RATE_LIMIT_EXCEEDED", S("slow down")));
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("Plaid couldn't finish the import (RATE_LIMIT_EXCEEDED). Try again."));
}

TEST_CASE("Plaid client: INVALID_ACCESS_TOKEN on sync disconnects the saved bank") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    REQUIRE(PlaidSettings::connected(r.settings));
    PlaidSettings::saveCursor(r.settings, S("cursor-1"));

    r.transport.calls.clear();
    r.transport.replies.push_back(failure(400, "INVALID_ACCESS_TOKEN", S("bad token")));
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("The saved bank connection stopped working, so it was disconnected. Import again to reconnect."));
    CHECK_FALSE(PlaidSettings::connected(r.settings));
    CHECK(PlaidSettings::cursor(r.settings).isEmpty());
    CHECK(PlaidSettings::hasSavedKeys(r.settings));  // the keys stay
}

TEST_CASE("Plaid client: ITEM_NOT_FOUND on sync disconnects the saved bank the same way") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    r.transport.replies.push_back(failure(400, "ITEM_NOT_FOUND"));
    const PlaidFetch f = r.fetch();
    CHECK(f.error == S("The saved bank connection stopped working, so it was disconnected. Import again to reconnect."));
    CHECK_FALSE(PlaidSettings::connected(r.settings));
}

TEST_CASE("Plaid client: a saved token and cursor skip the token calls and send the cursor") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    PlaidSettings::saveCursor(r.settings, S("cursor-1"));

    r.transport.calls.clear();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t2", "Gym", 20.0)}, "cursor-2", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.size() == 1);
    CHECK(f.nextCursor == S("cursor-2"));
    REQUIRE(r.transport.calls.size() == 1);
    CHECK(r.transport.calls[0].path == S("/transactions/sync"));
    CHECK(r.transport.calls[0].body["cursor"].toString() == S("cursor-1"));
    CHECK(r.transport.calls[0].body["access_token"].toString() == S("access-sandbox-xyz"));
}

TEST_CASE("Plaid client: no added transactions on a later sync is nothing new, not an error") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    PlaidSettings::saveCursor(r.settings, S("cursor-1"));

    r.transport.calls.clear();
    r.transport.replies.push_back(syncPage(QJsonArray(), "cursor-1", false, "HISTORICAL_UPDATE_COMPLETE"));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.isEmpty());
    CHECK(f.nextCursor == S("cursor-1"));
    CHECK(r.transport.calls.size() == 1);  // no retry
}

TEST_CASE("Plaid client: a sync changed during paging restarts from the starting cursor") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", true));
    r.transport.replies.push_back(failure(400, "TRANSACTIONS_SYNC_MUTATION_DURING_PAGINATION"));
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33), txn("t2", "Gym", 20.0)}, "cursor-2", false));
    const PlaidFetch f = r.fetch();
    CHECK(f.error.isEmpty());
    CHECK(f.added.size() == 2);  // the first page is not kept twice
    CHECK(f.nextCursor == S("cursor-2"));
    REQUIRE(r.transport.count("/transactions/sync") == 3);
    CHECK_FALSE(r.transport.nth("/transactions/sync", 2).body.contains("cursor"));
}

TEST_CASE("Plaid client: environment keys win over saved keys") {
    Rig r;  // saved keys are kClientId / kSecret
    qputenv("PLAID_CLIENT_ID", "env-client-id");
    qputenv("PLAID_SECRET", "env-secret");
    const PlaidKeys keys = PlaidSettings::keys(r.settings);
    CHECK(keys.fromEnvironment);
    CHECK(keys.clientId == S("env-client-id"));
    CHECK(keys.secret == S("env-secret"));

    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    REQUIRE_FALSE(r.transport.calls.empty());
    for (const Call &c : r.transport.calls) {
        CHECK(c.clientId == S("env-client-id"));
        CHECK(c.secret == S("env-secret"));
    }
    qunsetenv("PLAID_CLIENT_ID");
    qunsetenv("PLAID_SECRET");
}

TEST_CASE("Plaid client: environment keys alone are enough") {
    Rig r(false);
    qputenv("PLAID_CLIENT_ID", "env-client-id");
    qputenv("PLAID_SECRET", "env-secret");
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    CHECK(r.fetch().error.isEmpty());
    CHECK_FALSE(PlaidSettings::hasSavedKeys(r.settings));
    qunsetenv("PLAID_CLIENT_ID");
    qunsetenv("PLAID_SECRET");
}

TEST_CASE("Plaid client: only one environment key falls back to the saved keys") {
    Rig r;
    qputenv("PLAID_CLIENT_ID", "env-client-id");
    const PlaidKeys keys = PlaidSettings::keys(r.settings);
    CHECK_FALSE(keys.fromEnvironment);
    CHECK(keys.clientId == S(kClientId));
    CHECK(keys.secret == S(kSecret));
    qunsetenv("PLAID_CLIENT_ID");
}

TEST_CASE("Plaid client: no error sentence contains the secret") {
    const QVector<PlaidReply> replies = {
        failure(400, "INVALID_API_KEYS", S(kSecret) + S(" is not a valid secret")),
        failure(429, "RATE_LIMIT_EXCEEDED", S("secret ") + S(kSecret)),
        failure(500, "INTERNAL_SERVER_ERROR", S(kSecret)),
        networkDown(),
        timedOut(),
    };
    for (const PlaidReply &reply : replies) {
        Rig r;
        r.transport.replies.push_back(reply);
        const PlaidFetch f = r.fetch();
        CHECK_FALSE(f.error.isEmpty());
        CHECK_FALSE(f.error.contains(S(kSecret)));
        CHECK_FALSE(f.error.contains(S(kClientId)));
    }
}

TEST_CASE("Plaid client: no error sentence contains the access token") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    r.transport.replies.push_back(failure(500, "INTERNAL_SERVER_ERROR", S("access-sandbox-xyz failed")));
    const PlaidFetch f = r.fetch();
    CHECK_FALSE(f.error.isEmpty());
    CHECK_FALSE(f.error.contains(S("access-sandbox-xyz")));
}

TEST_CASE("Plaid client: saving, checking and removing keys round trips") {
    qunsetenv("PLAID_CLIENT_ID");
    qunsetenv("PLAID_SECRET");
    QTemporaryDir dir;
    QSettings settings(dir.filePath("keys.ini"), QSettings::IniFormat);
    CHECK_FALSE(PlaidSettings::hasSavedKeys(settings));
    CHECK(PlaidSettings::keys(settings).isEmpty());

    PlaidSettings::saveKeys(settings, S("my-client"), S("my-secret"));
    CHECK(PlaidSettings::hasSavedKeys(settings));
    const PlaidKeys keys = PlaidSettings::keys(settings);
    CHECK_FALSE(keys.isEmpty());
    CHECK_FALSE(keys.fromEnvironment);
    CHECK(keys.clientId == S("my-client"));
    CHECK(keys.secret == S("my-secret"));

    PlaidSettings::removeKeys(settings);
    CHECK_FALSE(PlaidSettings::hasSavedKeys(settings));
    CHECK(PlaidSettings::keys(settings).isEmpty());
}

TEST_CASE("Plaid client: disconnect forgets the access token and cursor but keeps the keys") {
    Rig r;
    r.queueConnect();
    r.transport.replies.push_back(syncPage(QJsonArray{txn("t1", "Cafe", 4.33)}, "cursor-1", false));
    REQUIRE(r.fetch().error.isEmpty());
    PlaidSettings::saveCursor(r.settings, S("cursor-1"));
    CHECK(PlaidSettings::connected(r.settings));
    CHECK(PlaidSettings::cursor(r.settings) == S("cursor-1"));

    PlaidSettings::disconnect(r.settings);
    CHECK_FALSE(PlaidSettings::connected(r.settings));
    CHECK(PlaidSettings::accessToken(r.settings).isEmpty());
    CHECK(PlaidSettings::cursor(r.settings).isEmpty());
    CHECK(PlaidSettings::hasSavedKeys(r.settings));
}
