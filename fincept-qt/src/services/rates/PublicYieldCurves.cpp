#include "services/rates/PublicYieldCurves.h"

#include "python/PythonRunner.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QPointer>
#include <QUrlQuery>

#include <utility>

namespace fincept::services::rates {
namespace {

QString message(const char* text) {
    return QCoreApplication::translate("PublicYieldCurves", text);
}

QString source_arg(Source source) {
    switch (source) {
        case Source::Treasury: return QStringLiteral("treasury");
        case Source::Fred: return QStringLiteral("fred");
        case Source::Ecb: return QStringLiteral("ecb");
        case Source::ChinaBond: return QStringLiteral("chinabond");
    }
    Q_UNREACHABLE();
}

} // namespace

void fetch_yield_curve(Source source, QDate start, QDate end, const QObject* context, placeholder::Reply reply) {
    if (!start.isValid() || !end.isValid() || start > end || start.daysTo(end) > 400) {
        reply(placeholder::request_error(message("The yield curve date range is invalid.")));
        return;
    }

    python::PythonRunner::RunOptions options;
    options.timeout_ms = 55000;
    options.credential_allowlist = source == Source::Fred ? QStringList{QStringLiteral("FRED_API_KEY")} : QStringList{};
    options.max_output_bytes = 1024 * 1024;
    python::PythonRunner::instance().run_with_options(
        QStringLiteral("public_yield_curves.py"),
        {source_arg(source), start.toString(Qt::ISODate), end.toString(Qt::ISODate)}, options,
        [guard = QPointer<const QObject>(context), scoped = context != nullptr,
         reply = std::move(reply)](const python::PythonResult& result) {
            if (scoped && guard.isNull())
                return;
            const QJsonDocument envelope = QJsonDocument::fromJson(result.output.toUtf8());
            const QJsonObject body = envelope.object();
            if (result.success && body.value(QStringLiteral("success")).toBool() && body.value(QStringLiteral("data")).isObject()) {
                reply(envelope);
                return;
            }
            const QString reason = body.value(QStringLiteral("error")).toString(
                body.value(QStringLiteral("message")).toString());
            const QString fallback = result.success ? message("The yield curve source returned an unreadable response.")
                                                    : message("The yield curve data script could not complete. Try again.");
            reply(placeholder::request_error(reason.isEmpty() ? fallback : reason));
        });
}

placeholder::LiveFn yield_curve_provider(Source source) {
    return [source](const QString& key, const QObject* context, placeholder::Reply reply) {
        const QUrlQuery query{QUrl(key)};
        const QString start_param = query.queryItemValue(QStringLiteral("start_date"));
        const QString end_param = query.queryItemValue(QStringLiteral("end_date"));
        const QDate end = end_param.isEmpty() ? QDate::currentDate() : QDate::fromString(end_param, Qt::ISODate);
        const int lookback = source == Source::Ecb ? 14 : source == Source::ChinaBond ? 65 : 380;
        const QDate start = start_param.isEmpty() ? end.addDays(-lookback) : QDate::fromString(start_param, Qt::ISODate);
        fetch_yield_curve(source, start, end, context, std::move(reply));
    };
}

} // namespace fincept::services::rates
