#include "no_auth/data_sources/providers/CboeVixSettlement.h"

#include "network/http/HttpClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QTimeZone>

namespace fincept::no_auth::data_sources {
namespace {

void request_settlement(QDate date, int days_left, const QObject* context, placeholder::Reply reply) {
    if (days_left == 0) {
        reply(placeholder::request_error(
            QCoreApplication::translate("DataSources", "Cboe published no VX settlements in the past week.")));
        return;
    }
    const auto url = QStringLiteral("https://www.cboe.com/us/futures/market_statistics/settlement/csv?dt=%1")
                         .arg(date.toString(Qt::ISODate));
    HttpClient::instance().get_raw(
        url,
        [date, days_left, context, reply = std::move(reply)](const Result<QByteArray>& response) {
            if (response.is_err()) {
                reply(placeholder::request_error(
                    QCoreApplication::translate("DataSources", "Cboe settlement request failed: %1")
                        .arg(QString::fromStdString(response.error()))));
                return;
            }
            const auto result = parse_cboe_vix_settlement(response.value(), date);
            if (result.is_err()) {
                reply(placeholder::request_error(QString::fromStdString(result.error())));
            } else if (result.value().isEmpty()) {
                request_settlement(date.addDays(-1), days_left - 1, context, reply);
            } else {
                reply(QJsonDocument(QJsonObject{{"success", true},
                                                {"data", result.value()},
                                                {"meta", QJsonObject{{"source", "cboe-settlement"}}}}));
            }
        },
        context, {{"Accept", "text/csv"}});
}

} // namespace

void fetch_cboe_vix_settlement(const QString& /*request_key*/, const QObject* context, placeholder::Reply reply) {
    const QTimeZone exchange_zone("America/Chicago");
    const QDate date = QDateTime::currentDateTimeUtc().toTimeZone(exchange_zone).date();
    request_settlement(date, 7, context, std::move(reply));
}

} // namespace fincept::no_auth::data_sources
