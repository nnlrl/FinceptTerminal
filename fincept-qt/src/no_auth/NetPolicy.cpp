#include "no_auth/NetPolicy.h"

#include "no_auth/Config.h"

#include <QNetworkReply>
#include <QVariant>

namespace fincept::no_auth::net {

namespace {

QStringView policy_host(QStringView host) {
    if (host.endsWith(QLatin1Char('.')))
        host.chop(1);
    return host;
}

constexpr auto kRedirectRejectionProperty = "_fincept_http_redirect_rejection";

const char* redirect_method(const QNetworkReply* reply) {
    switch (reply->operation()) {
        case QNetworkAccessManager::GetOperation:
            return "GET";
        case QNetworkAccessManager::PostOperation:
            return "POST";
        case QNetworkAccessManager::PutOperation:
            return "PUT";
        case QNetworkAccessManager::DeleteOperation:
            return "DELETE";
        case QNetworkAccessManager::HeadOperation:
            return "HEAD";
        default:
            return "OTHER";
    }
}

} // namespace

bool allows(QByteArrayView method, const QUrl& url, const QUrl& api_base) {
    if constexpr (kNoAuth) {
        const QString host = url.host();
        const QString base_host = api_base.host();
        const auto name = policy_host(host);
        if (name.compare(QLatin1String("api.fincept.in"), Qt::CaseInsensitive) == 0 ||
            (!name.isEmpty() && name.compare(policy_host(base_host), Qt::CaseInsensitive) == 0)) {
            const QString path = url.path(QUrl::FullyEncoded);
            // MarketSearchService has no fallback data source.
            return method == "GET" &&
                   (path == QLatin1String("/symbols/search") || path == QLatin1String("/market/search"));
        }
    }
    return true;
}

void guard_redirects(QNetworkReply* reply, const QUrl& api_base) {
    QObject::connect(reply, &QNetworkReply::redirected, reply,
                     [reply, api_base, previous_scheme = reply->url().scheme()](const QUrl& target) mutable {
                         // Qt 6.8.3 resolves Location and updates operation() before emitting redirected().
                         const char* rejection = nullptr;
                         if (!allows(redirect_method(reply), target, api_base))
                             rejection = kRejectMessage;
                         else if (previous_scheme == QLatin1String("https") && target.scheme() == QLatin1String("http"))
                             rejection = "Network error: Insecure redirect";
                         if (rejection) {
                             reply->setProperty(kRedirectRejectionProperty, QByteArray(rejection));
                             reply->abort();
                             return;
                         }
                         previous_scheme = target.scheme();
                         emit reply->redirectAllowed();
                     });
}

QByteArray redirect_rejection(const QNetworkReply* reply) {
    return reply->property(kRedirectRejectionProperty).toByteArray();
}

} // namespace fincept::no_auth::net
