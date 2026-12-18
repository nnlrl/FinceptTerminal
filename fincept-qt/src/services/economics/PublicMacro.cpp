#include "services/economics/PublicMacro.h"

#include "python/PythonRunner.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QUrlQuery>

#include <memory>

namespace fincept::services::macro {
namespace {

// Match the public_macro.py adapter's own failures, never reinterpret upstream diagnostics.
QString public_macro_failure(const QString& error) {
    static const char* const messages[] = {
        QT_TRANSLATE_NOOP("PublicMacro", "World Bank returned unreadable indicator data."),
        QT_TRANSLATE_NOOP("PublicMacro", "Install the AKShare data package to load China macro indicators."),
        QT_TRANSLATE_NOOP("PublicMacro", "The selected macro source does not cover this country."),
        QT_TRANSLATE_NOOP("PublicMacro", "The macro year range is invalid."),
        QT_TRANSLATE_NOOP("PublicMacro", "BIS returned unreadable policy-rate data."),
        QT_TRANSLATE_NOOP("PublicMacro", "BIS returned no usable policy-rate observations."),
        QT_TRANSLATE_NOOP("PublicMacro", "Invalid macro data request."),
        QT_TRANSLATE_NOOP("PublicMacro", "Unknown macro data request."),
        QT_TRANSLATE_NOOP("PublicMacro", "The public macro data script could not complete. Try again."),
        QT_TRANSLATE_NOOP("PublicMacro", "AKShare could not load GDP Growth (Year to Date) from Eastmoney."),
        QT_TRANSLATE_NOOP("PublicMacro", "AKShare could not load Consumer Price Inflation from Eastmoney."),
        QT_TRANSLATE_NOOP("PublicMacro", "AKShare could not load Manufacturing PMI from Eastmoney."),
    };
    for (const char* message : messages)
        if (error == QLatin1String(message))
            return QCoreApplication::translate("PublicMacro", message);
    return error;
}

struct Market {
    QString id;
    QString slug;
    QString name;
};

QList<Market> markets() {
    return {
        {QStringLiteral("us"), QStringLiteral("united-states"),
         QCoreApplication::translate("PublicMacro", "United States")},
        {QStringLiteral("cn"), QStringLiteral("china"), QCoreApplication::translate("PublicMacro", "China")},
        {QStringLiteral("eu"), QStringLiteral("euro-area"), QCoreApplication::translate("PublicMacro", "Euro Area")},
    };
}

QString market_id(QString country) {
    country = country.simplified().toLower();
    country.replace(QLatin1Char(' '), QLatin1Char('-'));
    country.replace(QLatin1Char('_'), QLatin1Char('-'));
    if (country == QLatin1String("usa"))
        return QStringLiteral("us");
    if (country == QLatin1String("chn"))
        return QStringLiteral("cn");
    if (country == QLatin1String("eurozone") || country == QLatin1String("xm"))
        return QStringLiteral("eu");
    for (const auto& market : markets())
        if (country == market.id || country == market.slug)
            return market.id;
    return {};
}

QString market_key(QUrl url, const QString& market) {
    QUrlQuery query(url);
    query.removeAllQueryItems(QStringLiteral("market"));
    query.addQueryItem(QStringLiteral("market"), market);
    url.setQuery(query);
    return url.toString(QUrl::FullyEncoded);
}

void fetch_markets(const QString& dataset, const QUrl& url, const QList<Market>& wanted, const QString& row_key,
                   const QObject* context, placeholder::Reply reply) {
    struct State {
        QList<QJsonObject> results;
        qsizetype remaining;
    };
    auto state = std::make_shared<State>(State{QList<QJsonObject>(wanted.size()), wanted.size()});
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        placeholder::answer(dataset, market_key(url, wanted[i].id), context,
                            [state, i, wanted, row_key, dataset, reply](const QJsonDocument& response) {
            state->results[i] = response.object();
            if (--state->remaining)
                return;

            QJsonArray rows;
            QJsonObject sources_by_market;
            QStringList source_names;
            QStringList errors;
            bool succeeded = false;
            for (qsizetype index = 0; index < wanted.size(); ++index) {
                const auto& result = state->results[index];
                const auto& market = wanted[index];
                const auto source = result.value(QStringLiteral("meta")).toObject();
                const auto source_name = source.value(QStringLiteral("source_name")).toString();
                if (result.value(QStringLiteral("success")).toBool()) {
                    succeeded = true;
                    sources_by_market.insert(market.id, source);
                    if (!source_name.isEmpty() && !source_names.contains(source_name))
                        source_names.append(source_name);
                    const auto data_rows = result.value(QStringLiteral("data")).toObject().value(row_key).toArray();
                    for (const auto& value : data_rows) {
                        auto row = value.toObject();
                        row.insert(QStringLiteral("source"), source.value(QStringLiteral("source")));
                        row.insert(QStringLiteral("source_name"), source_name);
                        rows.append(row);
                    }
                } else {
                    const auto error = result.value(QStringLiteral("message")).toString();
                    errors.append(QCoreApplication::translate("PublicMacro", "%1: %2").arg(market.name, error));
                    QJsonObject row{{QStringLiteral("source_error"), error}};
                    if (row_key == QLatin1String("inverted_yields")) {
                        row.insert(QStringLiteral("country"), market.name);
                        for (const auto* field : {"date", "year_2", "year_10", "spread_bp", "inverted"})
                            row.insert(QLatin1String(field), QJsonValue::Null);
                    } else {
                        row.insert(QStringLiteral("country_slug"), market.slug);
                        for (const auto* field : {"bond_10y_yield", "bond_10y_date", "cb_rate", "cb_rate_date",
                                                  "cb_observation_date", "main_spread_value", "fetched_at"})
                            row.insert(QLatin1String(field), QJsonValue::Null);
                    }
                    rows.append(row);
                }
            }
            if (!succeeded) {
                reply(placeholder::request_error(errors.join(QLatin1Char('\n'))));
                return;
            }
            const QJsonObject data{{row_key, rows}, {QStringLiteral("total_count"), rows.size()}};
            const QJsonObject meta{{QStringLiteral("dataset"), dataset},
                                   {QStringLiteral("sources_by_market"), sources_by_market},
                                   {QStringLiteral("source_name"), source_names.join(QStringLiteral(" / "))}};
            reply(QJsonDocument(QJsonObject{{QStringLiteral("success"), true}, {QStringLiteral("data"), data},
                                            {QStringLiteral("meta"), meta}}));
        });
    }
}

} // namespace

placeholder::LiveFn public_macro_provider(const QString& provider) {
    return [provider](const QString& key, const QObject* context, placeholder::Reply reply) {
        const QUrl url(key);
        const QString operation = url.path().section(QLatin1String("/macro/"), -1);
        const QString action = operation.section(QLatin1Char('/'), 1);
        const QUrlQuery query(url);
        QJsonObject args;
        for (const auto& [name, value] : query.queryItems(QUrl::FullyDecoded))
            args.insert(name, value);
        python::PythonRunner::RunOptions options;
        options.timeout_ms = 55000;
        options.max_output_bytes = 2 * 1024 * 1024;
        if (action == QLatin1String("inverted-yields") && provider == QLatin1String("us"))
            options.credential_allowlist = QStringList{QStringLiteral("FRED_API_KEY")};
        python::PythonRunner::instance().run_with_options(
            QStringLiteral("public_macro.py"),
            {provider, action,
             QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))}, options,
            [guard = QPointer<const QObject>(context), scoped = context != nullptr,
             reply = std::move(reply)](const python::PythonResult& result) {
                if (scoped && guard.isNull())
                    return;
                const auto envelope = QJsonDocument::fromJson(result.output.toUtf8());
                const auto root = envelope.object();
                if (result.success && root.value(QStringLiteral("success")).toBool() && root.value(QStringLiteral("data")).isObject()) {
                    reply(envelope);
                    return;
                }
                const QString error = root.value(QStringLiteral("error")).toString(
                    root.value(QStringLiteral("message")).toString());
                const QString fallback =
                    result.success
                        ? QCoreApplication::translate("PublicMacro", "The macro source returned unreadable data.")
                        : QCoreApplication::translate("PublicMacro",
                                                      "The public macro data script could not complete. Try again.");
                reply(placeholder::request_error(error.isEmpty() ? fallback : public_macro_failure(error)));
            });
    };
}

void fetch_public_macro(const QString& dataset, const QString& request_key, const QObject* context,
                        placeholder::Reply reply) {
    const QUrl url(request_key);
    const QUrlQuery query(url);
    const QString country = query.queryItemValue(QStringLiteral("country"));
    const QString market = market_id(country);
    if (dataset.startsWith(QLatin1String("macro.ceic.")) && dataset != QLatin1String("macro.ceic.series.countries")) {
        const QString key = country.isEmpty() ? request_key
                                             : market_key(url, market.isEmpty() ? QStringLiteral("unsupported") : market);
        placeholder::answer(dataset, key, context, std::move(reply));
    } else if (dataset == QLatin1String("macro.wgb.country-detail") || dataset == QLatin1String("macro.wgb.inverted-yields")) {
        const bool inverted = dataset.endsWith(QLatin1String("inverted-yields"));
        if (country.isEmpty() && query.queryItemValue(QStringLiteral("market")).isEmpty()) {
            QList<Market> wanted;
            for (const auto& entry : markets())
                if (!inverted || entry.id != QLatin1String("cn"))
                    wanted.append(entry);
            fetch_markets(dataset, url, wanted,
                          inverted ? QStringLiteral("inverted_yields") : QStringLiteral("country_detail"),
                          context, std::move(reply));
        } else {
            const QString key = country.isEmpty() ? request_key
                                                 : market_key(url, market.isEmpty() ? QStringLiteral("unsupported") : market);
            placeholder::answer(dataset, key, context, std::move(reply));
        }
    } else {
        placeholder::answer(dataset, request_key, context, std::move(reply));
    }
}

} // namespace fincept::services::macro
