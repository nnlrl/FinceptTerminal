#include "no_auth/placeholder/PlaceholderData.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QThreadPool>
#include <QUrlQuery>

#include <algorithm>

namespace fincept::placeholder {
namespace placeholder_detail {

constexpr QLatin1StringView kSource("placeholder");

QHash<QString, LiveFn>& live_sources() {
    static QHash<QString, LiveFn> sources;
    return sources;
}

QJsonDocument failure(const QString& message) {
    return QJsonDocument(QJsonObject{{QStringLiteral("success"), false}, {QStringLiteral("message"), message}});
}

QString expand_dates(const QString& text, const QDate& today) {
    static const QRegularExpression token(QStringLiteral("@D([+-][0-9]+)"));
    QString expanded;
    qsizetype end = 0;
    for (const auto& match : token.globalMatch(text)) {
        expanded += QStringView(text).mid(end, match.capturedStart() - end);
        expanded += today.addDays(match.capturedView(1).toLongLong()).toString(Qt::ISODate);
        end = match.capturedEnd();
    }
    expanded += QStringView(text).mid(end);
    return expanded;
}

// Keep samples and already-available live replies in submission order.
QThreadPool& placeholder_reply_pool() {
    struct SerialPool : QThreadPool {
        SerialPool() { setMaxThreadCount(1); }
    };
    static SerialPool pool;
    return pool;
}

void filter_calendar_fixture(const QString& dataset, const QUrlQuery& query, QJsonObject& data, QJsonObject& meta) {
    if (query.isEmpty())
        return;
    const QString start = query.queryItemValue(QStringLiteral("start_date"));
    const QString end = query.queryItemValue(QStringLiteral("end_date"));
    const QString symbol = query.queryItemValue(QStringLiteral("symbol"), QUrl::FullyDecoded);
    const auto date_field = dataset == QLatin1String("calendar.ipos")     ? QLatin1String("date")
                            : dataset == QLatin1String("calendar.splits") ? QLatin1String("payable_date")
                                                                          : QLatin1String("datetime");
    QJsonArray matching;
    for (const auto& value : data.value(QStringLiteral("events")).toArray()) {
        const auto row = value.toObject();
        const auto day = row.value(date_field).toString().left(10);
        if ((!start.isEmpty() && day < start) || (!end.isEmpty() && day > end))
            continue;
        if (!symbol.isEmpty() &&
            row.value(QStringLiteral("symbol")).toString().compare(symbol, Qt::CaseInsensitive) != 0)
            continue;
        matching.append(value);
    }

    const int page = std::clamp(query.queryItemValue(QStringLiteral("page")).toInt(), 1, 500);
    const int requested_size = query.queryItemValue(QStringLiteral("page_size")).toInt();
    const int size = requested_size > 0 ? std::min(requested_size, 100) : 50;
    const int begin = (page - 1) * size;
    const int total = static_cast<int>(matching.size());
    QJsonArray rows;
    for (int index = begin; index < std::min(begin + size, total); ++index)
        rows.append(matching.at(index));
    if (!start.isEmpty())
        data.insert(QStringLiteral("start_date"), start);
    if (!end.isEmpty())
        data.insert(QStringLiteral("end_date"), end);
    data.insert(QStringLiteral("resolved_symbol"), symbol);
    data.insert(QStringLiteral("events"), rows);
    meta.insert(QStringLiteral("pagination"), QJsonObject{{QStringLiteral("page"), page},
                                                          {QStringLiteral("page_size"), size},
                                                          {QStringLiteral("total"), total},
                                                          {QStringLiteral("total_pages"), (total + size - 1) / size},
                                                          {QStringLiteral("has_more"), begin + size < total}});
}

QJsonDocument sample(const QString& dataset_id, const QString& request_key) {
    const QUrlQuery query{QUrl(request_key)};
    if (dataset_id == QLatin1String("macro.wgb.country-detail")) {
        const QString country = query.queryItemValue(QStringLiteral("country"), QUrl::FullyDecoded).trimmed().toLower();
        if (!country.isEmpty() && country != QLatin1String("united-states") && country != QLatin1String("us")) {
            return failure(QCoreApplication::translate(
                "Placeholder", "Country details are only available for the United States sample."));
        }
    }
    QFile file;
    for (const auto& pack : {QStringLiteral("data"), QStringLiteral("macro"), QStringLiteral("geo")}) {
        file.setFileName(QStringLiteral(":/no_auth/%1/%2.json").arg(pack, dataset_id));
        if (file.open(QIODevice::ReadOnly))
            break;
    }
    if (!file.isOpen()) {
        return failure(QCoreApplication::translate("Placeholder", "No placeholder sample for %1 yet.").arg(dataset_id));
    }

    const QString text = QString::fromUtf8(file.readAll());
    const QDateTime now = QDateTime::currentDateTime();
    QJsonObject envelope = QJsonDocument::fromJson(expand_dates(text, now.date()).toUtf8()).object();
    if (!envelope.value(QStringLiteral("data")).isObject()) {
        return failure(QCoreApplication::translate("Placeholder", "Invalid placeholder sample for %1.").arg(dataset_id));
    }

    QJsonObject meta = envelope.value(QStringLiteral("meta")).toObject();
    if (dataset_id.startsWith(QLatin1String("calendar."))) {
        auto data = envelope.value(QStringLiteral("data")).toObject();
        filter_calendar_fixture(dataset_id, query, data, meta);
        envelope.insert(QStringLiteral("data"), data);
    }
    meta.insert(QStringLiteral("dataset"), dataset_id);
    meta.insert(QStringLiteral("source"), QString(kSource));
    meta.insert(QStringLiteral("source_name"), marker_text());
    meta.insert(QStringLiteral("as_of"), now.toUTC().toString(Qt::ISODateWithMs));
    envelope.insert(QStringLiteral("success"), true);
    envelope.insert(QStringLiteral("meta"), meta);
    return QJsonDocument(envelope);
}

} // namespace placeholder_detail

void answer(const QString& dataset_id, const QString& request_key, const QObject* context, Reply reply) {
    if (!reply)
        return;
    auto deliver = [guarded = QPointer<const QObject>(context), scoped = context != nullptr,
                    reply = std::move(reply)](const QJsonDocument& envelope) {
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [guarded, scoped, reply, envelope]() {
                if (!scoped || guarded)
                    reply(envelope);
            },
            Qt::QueuedConnection);
    };

    auto& pool = placeholder_detail::placeholder_reply_pool();
    const auto provider = placeholder_detail::live_sources().value(dataset_id);
    if (provider) {
        provider(request_key, context, [deliver](const QJsonDocument& envelope) {
            placeholder_detail::placeholder_reply_pool().start([deliver, envelope]() { deliver(envelope); });
        });
    } else {
        pool.start([dataset_id, request_key, deliver = std::move(deliver)]() {
            deliver(placeholder_detail::sample(dataset_id, request_key));
        });
    }
}

void register_live(const QString& dataset_id, LiveFn fn) {
    auto& sources = placeholder_detail::live_sources();
    if (fn)
        sources.insert(dataset_id, std::move(fn));
    else
        sources.remove(dataset_id);
}

bool is_placeholder(const QString& source) {
    return source == placeholder_detail::kSource;
}

QString marker_text() {
    return QCoreApplication::translate("Placeholder", "PLACEHOLDER DATA — sample, not real");
}

} // namespace fincept::placeholder
