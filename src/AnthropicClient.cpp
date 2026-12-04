#include "AnthropicClient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>

namespace {
const QUrl kMessagesUrl(QStringLiteral("https://api.anthropic.com/v1/messages"));
const char *const kApiVersion = "2026-10-21";
const char *const kFallbackBeta = "server-side-fallback-2026-07-01";
const char *const kEnvKey = "ANTHROPIC_API_KEY";
const QString kSettingsKey = QStringLiteral("anthropic/apiKey");
const char *const kNoKey = "Add your Anthropic API key to get a plan.";

PlanResult failed(const QString &error) {
    PlanResult result;
    result.error = error;
    return result;
}
}  // namespace

NetworkTransport::NetworkTransport() : manager_(std::make_unique<QNetworkAccessManager>()) {}

NetworkTransport::~NetworkTransport() { cancel(); }

void NetworkTransport::post(const QUrl &url, const QVector<QPair<QByteArray, QByteArray>> &headers,
                            const QByteArray &body, int timeoutMs, std::function<void(AiReply)> done) {
    cancel();
    QNetworkRequest request(url);
    for (const auto &header : headers) request.setRawHeader(header.first, header.second);
    request.setTransferTimeout(timeoutMs);
    QNetworkReply *reply = manager_->post(request, body);
    reply_ = reply;
    QObject::connect(reply, &QNetworkReply::finished, reply, [this, reply, done = std::move(done)] {
        reply_ = nullptr;
        reply->deleteLater();
        AiReply result;
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (status.isValid()) {
            result.httpStatus = status.toInt();
            result.body = reply->readAll();
        } else if (reply->error() == QNetworkReply::OperationCanceledError ||
                   reply->error() == QNetworkReply::TimeoutError) {
            // cancel() disconnects before aborting, so an abort seen here is the transfer timeout.
            result.failure = AiReply::Failure::Timeout;
        } else {
            result.failure = AiReply::Failure::Network;
        }
        done(result);
    });
}

void NetworkTransport::cancel() {
    if (!reply_) return;
    QNetworkReply *reply = reply_;
    reply_ = nullptr;
    QObject::disconnect(reply, nullptr, reply, nullptr);
    reply->abort();
    reply->deleteLater();
}

AnthropicClient::AnthropicClient(std::unique_ptr<AiTransport> transport)
    : transport_(transport ? std::move(transport) : std::make_unique<NetworkTransport>()) {}

void AnthropicClient::requestPlan(const QByteArray &requestBody, const QString &apiKey,
                                  std::function<void(PlanResult)> done) {
    const QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        done(failed(QString::fromUtf8(kNoKey)));
        return;
    }
    const int generation = ++generation_;
    const QVector<QPair<QByteArray, QByteArray>> headers{
        {"content-type", "application/json"},
        {"x-api-key", key.toUtf8()},
        {"anthropic-version", kApiVersion},
        {"anthropic-beta", kFallbackBeta}};
    transport_->post(kMessagesUrl, headers, requestBody, kTimeoutMs,
                     [this, generation, done = std::move(done)](const AiReply &reply) {
                         if (generation != generation_) return;
                         const QString error = anthropicErrorMessage(reply);
                         if (!error.isEmpty()) {
                             done(failed(error));
                             return;
                         }
                         PlanResult result;
                         result.ok = true;
                         result.body = reply.body;
                         done(result);
                     });
}

void AnthropicClient::cancel() {
    ++generation_;
    transport_->cancel();
}

QString anthropicErrorMessage(const AiReply &reply) {
    switch (reply.failure) {
    case AiReply::Failure::Network:
        return QStringLiteral("Can't reach Anthropic. Check your internet connection and try again.");
    case AiReply::Failure::Timeout:
        return QStringLiteral("Claude took too long to answer. Try again.");
    case AiReply::Failure::None: break;
    }
    const int status = reply.httpStatus;
    if (status >= 200 && status < 300) return QString();
    switch (status) {
    case 401: return QStringLiteral("Anthropic didn't accept this API key. Check it or paste a new one.");
    case 402: return QStringLiteral("Your Anthropic account needs billing set up before it can make a plan.");
    case 403: return QStringLiteral("This API key isn't allowed to use Claude. Check it in the Anthropic Console.");
    case 429: return QStringLiteral("Too many requests right now. Wait a minute and try again.");
    default: break;
    }
    if (status >= 500 && status < 600) return QStringLiteral("Claude is busy right now. Try again in a minute.");
    return QStringLiteral("Anthropic couldn't make a plan from this request (error %1).").arg(status);
}

QString ApiKeyStore::key() const {
    if (fromEnvironment()) return qEnvironmentVariable(kEnvKey).trimmed();
    return QSettings().value(kSettingsKey).toString().trimmed();
}

bool ApiKeyStore::fromEnvironment() const { return !qEnvironmentVariable(kEnvKey).trimmed().isEmpty(); }

void ApiKeyStore::save(const QString &key) { QSettings().setValue(kSettingsKey, key.trimmed()); }

void ApiKeyStore::remove() { QSettings().remove(kSettingsKey); }
