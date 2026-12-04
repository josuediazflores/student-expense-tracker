#include "PlaidClient.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace {
const QString kClientIdKey = QStringLiteral("plaid/clientId");
const QString kSecretKey = QStringLiteral("plaid/secret");
const QString kAccessTokenKey = QStringLiteral("plaid/accessToken");
const QString kCursorKey = QStringLiteral("plaid/cursor");

// Plaid's sandbox test bank with sample transactions.
const QString kInstitution = QStringLiteral("ins_109508");

const QString kTimedOut = QStringLiteral("Plaid took too long to answer. Try again in a minute.");
const QString kNoNetwork =
    QStringLiteral("Couldn't reach Plaid. Check your internet connection and try again.");
const QString kNotReady = QStringLiteral("The bank isn't ready yet. Try again in a minute.");
const QString kDisconnected = QStringLiteral(
    "The saved bank connection stopped working, so it was disconnected. Import again to reconnect.");

// Plaid's error_message can echo what was sent, so only the code reaches the sentence.
QString errorSentence(const QString &code) {
    if (code == QLatin1String("INVALID_API_KEYS"))
        return QStringLiteral("Plaid didn't accept those keys. Check the sandbox client ID and secret.");
    return QStringLiteral("Plaid couldn't finish the import (%1). Try again.").arg(code);
}
}  // namespace

void NetworkPlaidTransport::post(const QString &path, const QJsonObject &body,
                                 const QString &clientId, const QString &secret,
                                 std::function<void(const PlaidReply &)> done) {
    QNetworkRequest request(QUrl(QStringLiteral("https://sandbox.plaid.com") + path));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("PLAID-CLIENT-ID", clientId.toUtf8());
    request.setRawHeader("PLAID-SECRET", secret.toUtf8());
    request.setTransferTimeout(30000);
    QNetworkReply *reply = manager_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, done] {
        PlaidReply answer;
        answer.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        answer.body = reply->readAll();
        // An HTTP error status still carries Plaid's JSON error, so only a reply with no status
        // is a failed connection. The transfer timeout aborts the reply as canceled.
        const QNetworkReply::NetworkError error = reply->error();
        answer.timedOut = answer.status == 0 && (error == QNetworkReply::OperationCanceledError ||
                                                 error == QNetworkReply::TimeoutError);
        answer.networkError = answer.status == 0 && !answer.timedOut;
        reply->deleteLater();
        done(answer);
    });
}

namespace PlaidSettings {
PlaidKeys keys(const QSettings &settings) {
    const QString envId = qEnvironmentVariable("PLAID_CLIENT_ID");
    const QString envSecret = qEnvironmentVariable("PLAID_SECRET");
    if (!envId.isEmpty() && !envSecret.isEmpty()) return {envId, envSecret, true};
    return {settings.value(kClientIdKey).toString(), settings.value(kSecretKey).toString(), false};
}

void saveKeys(QSettings &settings, const QString &clientId, const QString &secret) {
    settings.setValue(kClientIdKey, clientId);
    settings.setValue(kSecretKey, secret);
}

void removeKeys(QSettings &settings) {
    settings.remove(kClientIdKey);
    settings.remove(kSecretKey);
}

bool hasSavedKeys(const QSettings &settings) {
    return !settings.value(kClientIdKey).toString().isEmpty() &&
           !settings.value(kSecretKey).toString().isEmpty();
}

QString accessToken(const QSettings &settings) { return settings.value(kAccessTokenKey).toString(); }

QString cursor(const QSettings &settings) { return settings.value(kCursorKey).toString(); }

void saveCursor(QSettings &settings, const QString &cursor) { settings.setValue(kCursorKey, cursor); }

bool connected(const QSettings &settings) { return !accessToken(settings).isEmpty(); }

void disconnect(QSettings &settings) {
    settings.remove(kAccessTokenKey);
    settings.remove(kCursorKey);
}
}  // namespace PlaidSettings

// One fetch: the keys it started with, what it has collected, and the retries it has used.
struct PlaidClient::Run {
    PlaidKeys keys;
    std::function<void(const PlaidFetch &)> done;
    QString startCursor;
    QJsonArray added;
    int retries = 0;
};

PlaidClient::PlaidClient(PlaidTransport &transport, QSettings &settings)
    : transport_(transport), settings_(settings) {}

void PlaidClient::setRetryDelays(const QVector<int> &milliseconds) { retryDelays_ = milliseconds; }

void PlaidClient::fetch(std::function<void(const PlaidFetch &)> done) {
    auto run = std::make_shared<Run>();
    run->keys = PlaidSettings::keys(settings_);
    run->done = std::move(done);
    if (run->keys.isEmpty()) {
        run->done({QStringLiteral("Add your Plaid sandbox keys first."), {}, {}});
        return;
    }
    const auto sync = [this, run] {
        run->startCursor = PlaidSettings::cursor(settings_);
        syncFrom(run, run->startCursor);
    };
    if (PlaidSettings::connected(settings_)) {
        sync();
        return;
    }
    const QJsonObject create{{QStringLiteral("institution_id"), kInstitution},
                             {QStringLiteral("initial_products"), QJsonArray{QStringLiteral("transactions")}}};
    post(run, QStringLiteral("/sandbox/public_token/create"), create, [this, run, sync](const QJsonObject &created) {
        const QJsonObject exchange{{QStringLiteral("public_token"), created.value(QStringLiteral("public_token"))}};
        post(run, QStringLiteral("/item/public_token/exchange"), exchange, [this, sync](const QJsonObject &exchanged) {
            settings_.setValue(kAccessTokenKey, exchanged.value(QStringLiteral("access_token")).toString());
            settings_.remove(kCursorKey);
            sync();
        });
    });
}

void PlaidClient::post(const std::shared_ptr<Run> &run, const QString &path, const QJsonObject &body,
                       std::function<void(const QJsonObject &)> next) {
    transport_.post(path, body, run->keys.clientId, run->keys.secret,
                    [this, run, next](const PlaidReply &reply) {
        if (reply.timedOut) {
            run->done({kTimedOut, {}, {}});
            return;
        }
        if (reply.networkError) {
            run->done({kNoNetwork, {}, {}});
            return;
        }
        QJsonParseError parse;
        const QJsonDocument document = QJsonDocument::fromJson(reply.body, &parse);
        if (parse.error != QJsonParseError::NoError || !document.isObject()) {
            run->done({errorSentence(QStringLiteral("unreadable reply")), {}, {}});
            return;
        }
        const QJsonObject object = document.object();
        const QString code = object.value(QStringLiteral("error_code")).toString();
        if (reply.status >= 200 && reply.status < 300 && code.isEmpty()) {
            next(object);
            return;
        }
        if (code == QLatin1String("TRANSACTIONS_SYNC_MUTATION_DURING_PAGINATION")) {
            retry(run, errorSentence(code));
            return;
        }
        if (code == QLatin1String("INVALID_ACCESS_TOKEN") || code == QLatin1String("ITEM_NOT_FOUND")) {
            PlaidSettings::disconnect(settings_);
            run->done({kDisconnected, {}, {}});
            return;
        }
        run->done({errorSentence(code.isEmpty() ? QStringLiteral("HTTP %1").arg(reply.status) : code), {}, {}});
    });
}

void PlaidClient::syncFrom(const std::shared_ptr<Run> &run, const QString &cursor) {
    QJsonObject body{{QStringLiteral("access_token"), PlaidSettings::accessToken(settings_)},
                     {QStringLiteral("count"), 500}};
    if (!cursor.isEmpty()) body.insert(QStringLiteral("cursor"), cursor);
    post(run, QStringLiteral("/transactions/sync"), body, [this, run](const QJsonObject &page) {
        for (const QJsonValue &transaction : page.value(QStringLiteral("added")).toArray())
            run->added.append(transaction);
        const QString nextCursor = page.value(QStringLiteral("next_cursor")).toString();
        if (page.value(QStringLiteral("has_more")).toBool()) {
            syncFrom(run, nextCursor);
            return;
        }
        // Right after connecting, the sandbox answers with nothing until its sample data is in.
        const bool notReady =
            page.value(QStringLiteral("transactions_update_status")).toString() == QLatin1String("NOT_READY") ||
            (run->startCursor.isEmpty() && run->added.isEmpty());
        if (notReady) {
            retry(run, kNotReady);
            return;
        }
        run->done({QString(), run->added, nextCursor});
    });
}

// Syncs again from the starting cursor after the next delay, dropping the pages collected so far.
void PlaidClient::retry(const std::shared_ptr<Run> &run, const QString &errorWhenOut) {
    if (run->retries >= retryDelays_.size()) {
        run->done({errorWhenOut, {}, {}});
        return;
    }
    QTimer::singleShot(retryDelays_.at(run->retries++), &timers_, [this, run] {
        run->added = QJsonArray();
        syncFrom(run, run->startCursor);
    });
}
