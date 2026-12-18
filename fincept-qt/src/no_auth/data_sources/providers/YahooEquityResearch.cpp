#include "no_auth/data_sources/providers/YahooEquityResearch.h"

#include "python/PythonRunner.h"
#include "services/options/CurveDataService.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

namespace fincept::no_auth::data_sources {
namespace {

void fetch_yahoo_equity(const QString& dataset, const QString& request_key, placeholder::Reply reply) {
    const QUrl url(request_key);
    const QUrlQuery query(url);
    const QString segment = url.path(QUrl::FullyEncoded).section(QLatin1Char('/'), 3, 3);
    const QString symbol = QUrl::fromPercentEncoding(segment.toUtf8()).trimmed().toUpper();
    // Reject malformed requests without giving them a chance to be read as command flags.
    static const QRegularExpression yahoo_symbol(QStringLiteral("^[A-Z0-9^][A-Z0-9.^=-]{0,31}$"));
    if (!yahoo_symbol.match(symbol).hasMatch()) {
        reply(placeholder::request_error(
            QCoreApplication::translate("DataSources", "Enter a valid Yahoo Finance symbol.")));
        return;
    }

    QStringList args{dataset, symbol};
    if (dataset == QLatin1String("options")) {
        const QString expiration = query.queryItemValue(QStringLiteral("expiration"));
        if (!expiration.isEmpty()) {
            if (!QDate::fromString(expiration, Qt::ISODate).isValid()) {
                reply(placeholder::request_error(
                    QCoreApplication::translate("DataSources", "Enter a valid option expiration date.")));
                return;
            }
            args << QStringLiteral("--expiration") << expiration;
        }
    } else {
        const QString limit_key = dataset == QLatin1String("analyst") ? QStringLiteral("upgrades_limit")
                                                                      : QStringLiteral("transactions_limit");
        const QString limit = query.queryItemValue(limit_key);
        if (!limit.isEmpty())
            args << QStringLiteral("--limit") << limit;
    }

    python::PythonRunner::RunOptions options;
    options.credential_allowlist = QStringList{};
    options.max_output_bytes = 4 * 1024 * 1024;
    python::PythonRunner::instance().run_with_options(
        QStringLiteral("equity_research_yahoo.py"), args, options,
        [dataset, request_key, reply = std::move(reply)](python::PythonResult result) {
            const auto response = QJsonDocument::fromJson(result.output.toUtf8());
            if (!result.success && response.object().value(QStringLiteral("error")).toString().isEmpty()) {
                reply(placeholder::request_error(QCoreApplication::translate(
                    "DataSources", "The Yahoo Finance data script could not complete. Try again.")));
                return;
            }
            const auto curve = result.success && dataset == QLatin1String("options")
                                   ? services::options::CurveDataService::instance().zero_curve_now()
                                   : services::options::rates::ZeroCurve{};
            reply(yahoo_equity_envelope(response, dataset, request_key, QDateTime::currentDateTimeUtc(), curve));
        });
}

} // namespace

void fetch_yahoo_analyst(const QString& request_key, const QObject*, placeholder::Reply reply) {
    fetch_yahoo_equity(QStringLiteral("analyst"), request_key, std::move(reply));
}

void fetch_yahoo_options(const QString& request_key, const QObject*, placeholder::Reply reply) {
    fetch_yahoo_equity(QStringLiteral("options"), request_key, std::move(reply));
}

void fetch_yahoo_ownership(const QString& request_key, const QObject*, placeholder::Reply reply) {
    fetch_yahoo_equity(QStringLiteral("ownership"), request_key, std::move(reply));
}

} // namespace fincept::no_auth::data_sources
