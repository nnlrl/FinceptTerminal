#include "no_auth/NetPolicy.h"

#include "no_auth/Config.h"

namespace fincept::no_auth::net {

namespace {

QStringView policy_host(QStringView host) {
    if (host.endsWith(QLatin1Char('.')))
        host.chop(1);
    return host;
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

} // namespace fincept::no_auth::net
