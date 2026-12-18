#include "no_auth/data_sources/providers/CoinGeckoOverview.h"

#include "network/http/HttpClient.h"
#include "storage/secure/SecureStorage.h"

#include <QCoreApplication>
#include <QJsonObject>

namespace fincept::no_auth::data_sources {

placeholder::LiveFn coingecko_overview_provider(CoinGeckoDataset dataset, CoinGeckoAccess access) {
    return [dataset, access](const QString&, const QObject* context, placeholder::Reply reply) {
        const auto secret = SecureStorage::instance().read(QString::fromLatin1(kCoinGeckoDemoCredential));
        if (secret.failed()) {
            reply(placeholder::request_error(QCoreApplication::translate(
                "DataSources", "Could not read the CoinGecko Demo key. Check Settings › Credentials.")));
            return;
        }
        const auto demo_key = secret.value.trimmed();
        if (demo_key.isEmpty() && access == CoinGeckoAccess::RequireDemo) {
            reply(placeholder::unavailable(
                QCoreApplication::translate("DataSources", "Add the CoinGecko Demo key in Settings › Credentials."),
                QStringLiteral("coingecko-demo")));
            return;
        }

        HttpClient::Headers headers{{"Accept", "application/json"}};
        if (!demo_key.isEmpty())
            headers.insert("x-cg-demo-api-key", demo_key.toUtf8());
        const auto url = dataset == CoinGeckoDataset::Global
                             ? QStringLiteral("https://api.coingecko.com/api/v3/global")
                             : QStringLiteral("https://api.coingecko.com/api/v3/search/trending");
        HttpClient::instance().get(
            url,
            [uses_demo = !demo_key.isEmpty(), dataset, reply = std::move(reply)](const Result<QJsonDocument>& response) {
                if (response.is_err()) {
                    const auto status = HttpClient::status_from_error(response.error());
                    if (status == 429)
                        reply(placeholder::request_error(QCoreApplication::translate(
                            "DataSources", "CoinGecko is rate-limiting requests (HTTP 429).")));
                    else if (status > 0)
                        reply(placeholder::request_error(
                            QCoreApplication::translate("DataSources", "CoinGecko request failed (HTTP %1).")
                                .arg(status)));
                    else
                        reply(placeholder::request_error(QCoreApplication::translate(
                            "DataSources", "Could not load a valid response from CoinGecko.")));
                    return;
                }

                auto object = coingecko_overview_envelope(dataset, response.value()).object();
                if (object.value("success").toBool()) {
                    auto meta = object.value("meta").toObject();
                    meta.insert("source", uses_demo ? QStringLiteral("coingecko-demo") : QStringLiteral("coingecko"));
                    meta.insert("source_name", uses_demo ? QStringLiteral("CoinGecko Demo API")
                                                        : QStringLiteral("CoinGecko public API"));
                    object.insert("meta", meta);
                }
                reply(QJsonDocument(object));
            },
            context, headers);
    };
}

} // namespace fincept::no_auth::data_sources
