#include "services/market_data/SchwabOAuth.h"

#include "config/NautilusDataCredentials.h"
#include "storage/secure/SecureStorage.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>
#include <utility>


namespace fincept::schwab {

namespace {

const QString session_key = QStringLiteral("nautilus_schwab_oauth_session");
constexpr qint64 response_limit = 64 * 1024;

struct LocalAuth {
    SecretRead key = SecureStorage::instance().read(QLatin1String(nautilus_data::kSchwabKey));
    SecretRead secret = SecureStorage::instance().read(QLatin1String(nautilus_data::kSchwabSecret));
    SecretRead session = SecureStorage::instance().read(session_key);

    bool readable() const { return !key.failed() && !secret.failed() && !session.failed(); }
    bool configured() const { return !key.value.isEmpty() && !secret.value.isEmpty(); }
    QString binding() const {
        const auto pair = QJsonDocument(QJsonArray{key.value, secret.value}).toJson(QJsonDocument::Compact);
        return QString::fromLatin1(QCryptographicHash::hash(pair, QCryptographicHash::Sha256).toHex());
    }
    QJsonObject token() const {
        const auto value = QJsonDocument::fromJson(session.value.toUtf8()).object();
        return value.value("app_binding") == binding() ? value : QJsonObject{};
    }
};

QByteArray field(const QByteArray& name, const QString& value) {
    return name + '=' + QUrl::toPercentEncoding(value);
}

bool token_valid(const QString& token) {
    return !token.isEmpty() && token.size() <= 16 * 1024 &&
           std::all_of(token.cbegin(), token.cend(), [](QChar c) { return c.unicode() >= 33 && c.unicode() <= 126; });
}

void login_required(OAuth::Callback done) {
    done(QStringLiteral("login_required"), QStringLiteral("Sign in to Schwab in Settings > Credentials."));
}

} // namespace

OAuth& OAuth::instance() {
    static auto* network = new QNetworkAccessManager(QCoreApplication::instance());
    static auto* oauth = new OAuth(*network, network);
    return *oauth;
}

OAuth::OAuth(QNetworkAccessManager& network, QObject* parent) : QObject(parent), network_(network) {}

Authorization OAuth::begin(const QString& redirect_uri) {
    const QUrl redirect(redirect_uri, QUrl::StrictMode);
    const LocalAuth local;
    if (!local.readable() || !local.configured() || !redirect.isValid() || redirect.scheme() != QStringLiteral("https") ||
        (redirect.host() != QStringLiteral("127.0.0.1") && redirect.host() != QStringLiteral("localhost") &&
         redirect.host() != QStringLiteral("::1")) || redirect.hasQuery() || redirect.hasFragment() ||
        !redirect.userInfo().isEmpty()) {
        return {};
    }

    QByteArray random(32, Qt::Uninitialized);
    for (auto& byte : random)
        byte = static_cast<char>(QRandomGenerator::system()->generate() & 0xff);
    const QString state = QString::fromLatin1(random.toHex());
    QUrl url(QStringLiteral("https://api.schwabapi.com/v1/oauth/authorize"));
    // Encode the redirect URI once, including any escaped characters it contains.
    url.setQuery(QString::fromLatin1(field("client_id", local.key.value) + '&' +
                                    field("redirect_uri", redirect.toString(QUrl::FullyEncoded)) +
                                    "&response_type=code&" + field("state", state)), QUrl::StrictMode);
    return {url, redirect, state, local.binding()};
}

void OAuth::complete(const Authorization& attempt, const QString& callback_uri, Callback done) {
    QUrl callback(callback_uri, QUrl::StrictMode);
    const QUrlQuery query(callback);
    const auto codes = query.allQueryItemValues(QStringLiteral("code"), QUrl::FullyDecoded);
    const auto states = query.allQueryItemValues(QStringLiteral("state"), QUrl::FullyDecoded);
    callback.setQuery(QString());
    if (attempt.state.isEmpty() || callback != attempt.redirect || codes.size() != 1 || !token_valid(codes.front()) ||
        states != QStringList{attempt.state} || query.hasQueryItem(QStringLiteral("error"))) {
        done(QStringLiteral("authorization_invalid"), QStringLiteral("The Schwab callback URL or authorization state did not match."));
        return;
    }
    const LocalAuth local;
    const QByteArray form = "grant_type=authorization_code&" + field("code", codes.front()) + '&' +
                            field("redirect_uri", attempt.redirect.toString(QUrl::FullyEncoded));
    exchange(attempt.app_binding, local.session.value, form, std::move(done));
}

void OAuth::refresh(Callback done) {
    if (!refresh_waiters_.isEmpty()) {
        refresh_waiters_.append(std::move(done));
        return;
    }
    const LocalAuth local;
    if (!local.readable()) {
        done(QStringLiteral("unavailable"), QStringLiteral("Schwab credentials could not be read from secure storage."));
        return;
    }
    const QString refresh_token = local.token().value("refresh_token").toString();
    if (!local.configured() || !token_valid(refresh_token)) {
        login_required(std::move(done));
        return;
    }
    refresh_waiters_.append(std::move(done));
    exchange(local.binding(), local.session.value,
             "grant_type=refresh_token&" + field("refresh_token", refresh_token),
             [this](const QString& code, const QString& message) {
                 const auto waiters = std::exchange(refresh_waiters_, {});
                 for (const auto& waiter : waiters)
                     waiter(code, message);
             });
}

void OAuth::exchange(const QString& binding, const QString& previous_session, QByteArray form, Callback done) {
    if (pending_) {
        done(QStringLiteral("provider_transient"), QStringLiteral("A Schwab authorization request is already running."));
        return;
    }
    const LocalAuth local;
    if (!local.readable() || !local.configured() || binding != local.binding() || previous_session != local.session.value) {
        login_required(std::move(done));
        return;
    }
    const bool refreshing = form.startsWith("grant_type=refresh_token&");
    QNetworkRequest request(QUrl(QStringLiteral("https://api.schwabapi.com/v1/oauth/token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Authorization", "Basic " + (local.key.value + u':' + local.secret.value).toUtf8().toBase64());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    pending_ = true;
    auto* reply = network_.post(request, form);
    QTimer::singleShot(15000, reply, [reply]() {
        if (!reply->isFinished())
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > response_limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, binding, previous_session, refreshing, done = std::move(done)]() {
        pending_ = false;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto body = reply->read(response_limit + 1);
        reply->deleteLater();
        const auto payload = body.size() <= response_limit ? QJsonDocument::fromJson(body).object() : QJsonObject{};
        const LocalAuth current;
        if (!current.readable() || !current.configured() || current.binding() != binding ||
            current.session.value != previous_session) {
            login_required(done);
            return;
        }
        if (code == 400 && payload.value("error") == QStringLiteral("invalid_grant")) {
            if (refreshing && SecureStorage::instance().remove(session_key).is_err()) {
                done(QStringLiteral("unavailable"), QStringLiteral("The expired Schwab session could not be cleared."));
                return;
            }
            login_required(done);
            return;
        }
        if (code == 401 || payload.value("error") == QStringLiteral("invalid_client")) {
            done(QStringLiteral("provider_auth"), QStringLiteral("Schwab rejected the app credentials. Check Settings > Credentials."));
            return;
        }
        if (code == 429) {
            done(QStringLiteral("provider_rate_limited"), QStringLiteral("Schwab authorization rate limit exceeded. Retry later."));
            return;
        }
        if (!code || code >= 500) {
            done(QStringLiteral("provider_transient"), QStringLiteral("Schwab authorization is temporarily unavailable. Retry later."));
            return;
        }
        const QString access_token = payload.value("access_token").toString();
        const QString refresh_token = payload.value("refresh_token").toString(
            refreshing ? current.token().value("refresh_token").toString() : QString{});
        const int lifetime = payload.value("expires_in").toInt();
        if (code != 200 || reply->error() != QNetworkReply::NoError || !token_valid(access_token) ||
            !token_valid(refresh_token) || lifetime <= 0 ||
            payload.value("token_type").toString().compare(QStringLiteral("Bearer"), Qt::CaseInsensitive) != 0) {
            done(QStringLiteral("provider_response"), QStringLiteral("Schwab returned an invalid authorization response."));
            return;
        }
        const QJsonObject replacement{{"app_binding", binding}, {"access_token", access_token},
                                      {"refresh_token", refresh_token},
                                      {"access_expires", QDateTime::currentSecsSinceEpoch() + lifetime}};
        const QString stored = QString::fromUtf8(QJsonDocument(replacement).toJson(QJsonDocument::Compact));
        if (SecureStorage::instance().store_verified(session_key, stored).is_err()) {
            done(QStringLiteral("unavailable"), QStringLiteral("Schwab authorization could not be saved to secure storage."));
            return;
        }
        done({}, {});
    });
}

void OAuth::add_to_environment(QProcessEnvironment& env, bool include_token) {
    const LocalAuth local;
    const auto token = local.token();
    QString status = QStringLiteral("missing_key");
    if (!local.readable())
        status = QStringLiteral("storage_error");
    else if (local.configured())
        status = token_valid(token.value("refresh_token").toString()) ? QStringLiteral("available")
                                                                       : QStringLiteral("login_required");
    env.insert(QLatin1String(nautilus_data::kSchwabStatus), status);
    if (include_token && status == QStringLiteral("available") &&
        token.value("access_expires").toInteger() > QDateTime::currentSecsSinceEpoch() + 30 &&
        token_valid(token.value("access_token").toString())) {
        env.insert(QLatin1String(nautilus_data::kSchwabAccessToken), token.value("access_token").toString());
    }
}

} // namespace fincept::schwab
