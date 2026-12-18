#include "no_auth/data_sources/providers/CoinGeckoOverview.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimeZone>

namespace fincept::no_auth::data_sources {
namespace {

QJsonDocument global_envelope(const QJsonDocument& response) {
    const auto data = response.object().value("data").toObject();
    const auto market_cap = data.value("total_market_cap").toObject().value("usd");
    const auto volume = data.value("total_volume").toObject().value("usd");
    const auto change = data.value("market_cap_change_percentage_24h_usd");
    const auto dominance = data.value("market_cap_percentage").toObject();
    if (!market_cap.isDouble() || !volume.isDouble() || !change.isDouble() ||
        !dominance.value("btc").isDouble() || !dominance.value("eth").isDouble())
        return placeholder::request_error(
            QCoreApplication::translate("DataSources", "CoinGecko returned an incomplete global market overview."));

    QJsonObject meta;
    const auto updated_at = data.value("updated_at").toInteger();
    if (updated_at > 0)
        meta.insert("as_of", QDateTime::fromSecsSinceEpoch(updated_at, QTimeZone::UTC).toString(Qt::ISODate));

    return QJsonDocument(QJsonObject{
        {"success", true},
        {"data", QJsonObject{{"total_market_cap_usd", market_cap},
                             {"total_volume_usd", volume},
                             {"market_cap_change_percentage_24h_usd", change},
                             {"market_cap_percentage", dominance}}},
        {"meta", meta}});
}

QJsonDocument trending_envelope(const QJsonDocument& response) {
    const auto raw_coins = response.object().value("coins");
    if (!raw_coins.isArray())
        return placeholder::request_error(
            QCoreApplication::translate("DataSources", "CoinGecko returned an invalid trending coins list."));

    const auto entries = raw_coins.toArray();
    QJsonArray coins;
    for (const auto& entry : entries) {
        const auto item = entry.toObject().value("item").toObject();
        const auto name = item.value("name").toString();
        const auto symbol = item.value("symbol").toString();
        if (name.isEmpty() || symbol.isEmpty())
            continue;
        const auto rank = item.value("market_cap_rank");
        coins.append(QJsonObject{{"name", name}, {"symbol", symbol},
                                 {"market_cap_rank", rank.isDouble() ? rank : QJsonValue(QJsonValue::Null)}});
    }
    if (!entries.isEmpty() && coins.isEmpty())
        return placeholder::request_error(
            QCoreApplication::translate("DataSources", "CoinGecko returned no readable trending coins."));

    return QJsonDocument(QJsonObject{{"success", true}, {"data", QJsonObject{{"coins", coins}}}, {"meta", QJsonObject{}}});
}

} // namespace

QJsonDocument coingecko_overview_envelope(CoinGeckoDataset dataset, const QJsonDocument& response) {
    return dataset == CoinGeckoDataset::Global ? global_envelope(response) : trending_envelope(response);
}

} // namespace fincept::no_auth::data_sources
