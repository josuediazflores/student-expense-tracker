#pragma once

// Fetches new transactions from Plaid's sandbox test bank: connects once (public token, then an
// access token kept in the settings), then follows /transactions/sync from the saved cursor.
// The only code that talks to the network. Keys, secret and access token never go into an
// error sentence or a log.

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>

struct PlaidReply {
    int status = 0;
    QByteArray body;
    bool networkError = false;
    bool timedOut = false;
};

class PlaidTransport {
public:
    virtual ~PlaidTransport() = default;
    // path such as "/transactions/sync"; keys go in the PLAID-CLIENT-ID / PLAID-SECRET headers.
    virtual void post(const QString &path, const QJsonObject &body, const QString &clientId,
                      const QString &secret, std::function<void(const PlaidReply &)> done) = 0;
};

// QNetworkAccessManager to https://sandbox.plaid.com, JSON body, 30 s transfer timeout.
class NetworkPlaidTransport : public PlaidTransport {
public:
    void post(const QString &path, const QJsonObject &body, const QString &clientId,
              const QString &secret, std::function<void(const PlaidReply &)> done) override;

private:
    QNetworkAccessManager manager_;
};

struct PlaidKeys {
    QString clientId, secret;
    bool fromEnvironment = false;
    bool isEmpty() const { return clientId.isEmpty() || secret.isEmpty(); }
};

// Keys under the "plaid/" group of the QSettings passed in.
namespace PlaidSettings {
// PLAID_CLIENT_ID and PLAID_SECRET from the environment when both are set, else the saved ones.
PlaidKeys keys(const QSettings &settings);
void saveKeys(QSettings &settings, const QString &clientId, const QString &secret);
void removeKeys(QSettings &settings);
bool hasSavedKeys(const QSettings &settings);
QString accessToken(const QSettings &settings);
QString cursor(const QSettings &settings);
void saveCursor(QSettings &settings, const QString &cursor);
// An access token is saved.
bool connected(const QSettings &settings);
// Forgets the access token and cursor; the keys stay.
void disconnect(QSettings &settings);
}  // namespace PlaidSettings

// What PlaidFetch::error says when Plaid rejects the keys; the page matches on it.
inline const QString kInvalidApiKeysSentence =
    QStringLiteral("Plaid didn't accept those keys. Check the sandbox client ID and secret.");

struct PlaidFetch {
    QString error;  // one sentence for the student; empty when the fetch worked
    QJsonArray added;
    QString nextCursor;
};

class PlaidClient {
public:
    PlaidClient(PlaidTransport &transport, QSettings &settings);
    // Waits before each not-ready retry; default {2000, 4000, 8000} ms.
    void setRetryDelays(const QVector<int> &milliseconds);
    // Connects first when no access token is saved (and saves it, clearing the cursor), then
    // syncs from the saved cursor, following every page. Not ready (NOT_READY, or a first sync
    // with nothing added) retries from the starting cursor after each delay. The cursor is not
    // saved here: the page saves nextCursor once the import is kept.
    void fetch(std::function<void(const PlaidFetch &)> done);

private:
    struct Run;
    void post(const std::shared_ptr<Run> &run, const QString &path, const QJsonObject &body,
              std::function<void(const QJsonObject &)> next);
    void syncFrom(const std::shared_ptr<Run> &run, const QString &cursor);
    void retry(const std::shared_ptr<Run> &run, const QString &errorWhenOut);

    PlaidTransport &transport_;
    QSettings &settings_;
    QVector<int> retryDelays_{2000, 4000, 8000};
    // Owns the retry timers, so none fires after the client is gone.
    QObject timers_;
};
