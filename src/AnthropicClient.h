#pragma once

// Talks to the Claude Messages API for the spending plan. Qt Core and Network only. The API key
// goes in the x-api-key header and nowhere else: never in a body, a URL, an error or a log.

#include <QByteArray>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVector>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

struct AiReply {
    enum class Failure { None, Network, Timeout };
    int httpStatus = 0;     // 0 when no HTTP answer arrived
    QByteArray body;
    Failure failure = Failure::None;
};

// Sends one HTTP POST. Tests replace it with a fake.
class AiTransport {
public:
    virtual ~AiTransport() = default;
    virtual void post(const QUrl &url, const QVector<QPair<QByteArray, QByteArray>> &headers,
                      const QByteArray &body, int timeoutMs, std::function<void(AiReply)> done) = 0;
    // Drops the request in flight; its done is never called.
    virtual void cancel() = 0;
};

// The real transport: QNetworkAccessManager over HTTPS, QNetworkRequest::setTransferTimeout.
// One request at a time; a new post drops the one in flight.
class NetworkTransport : public AiTransport {
public:
    NetworkTransport();
    ~NetworkTransport() override;
    void post(const QUrl &url, const QVector<QPair<QByteArray, QByteArray>> &headers,
              const QByteArray &body, int timeoutMs, std::function<void(AiReply)> done) override;
    void cancel() override;

private:
    std::unique_ptr<QNetworkAccessManager> manager_;
    QPointer<QNetworkReply> reply_;
};

struct PlanResult {
    bool ok = false;
    QByteArray body;  // the response body when ok
    QString error;    // one plain sentence when not ok
};

// What the sheet talks to; view tests fake it.
class PlanClient {
public:
    virtual ~PlanClient() = default;
    virtual void requestPlan(const QByteArray &requestBody, const QString &apiKey,
                             std::function<void(PlanResult)> done) = 0;
    virtual void cancel() = 0;  // after cancel, done is never called
};

class AnthropicClient : public PlanClient {
public:
    // nullptr uses a NetworkTransport.
    explicit AnthropicClient(std::unique_ptr<AiTransport> transport = nullptr);
    void requestPlan(const QByteArray &requestBody, const QString &apiKey,
                     std::function<void(PlanResult)> done) override;
    void cancel() override;
    static constexpr int kTimeoutMs = 60000;

private:
    std::unique_ptr<AiTransport> transport_;
    // Bumped by every request and cancel, so a reply that raced a cancel is ignored.
    int generation_ = 0;
};

// One plain sentence for a failed reply; empty for a 2xx reply.
QString anthropicErrorMessage(const AiReply &reply);

// Where the key comes from: ANTHROPIC_API_KEY first, else QSettings key "anthropic/apiKey".
class ApiKeyStore {
public:
    virtual ~ApiKeyStore() = default;
    virtual QString key() const;            // empty when none
    virtual bool fromEnvironment() const;   // true when ANTHROPIC_API_KEY is set and non-empty
    virtual void save(const QString &key);  // trimmed, to QSettings
    virtual void remove();                  // from QSettings
};
