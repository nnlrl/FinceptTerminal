#include "no_auth/placeholder/PlaceholderData.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>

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

QJsonDocument sample(const QString& dataset_id) {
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
        QTimer::singleShot(0, QCoreApplication::instance(), [guarded, scoped, reply, envelope]() {
            if (!scoped || guarded)
                reply(envelope);
        });
    };

    const auto provider = placeholder_detail::live_sources().value(dataset_id);
    if (provider)
        provider(request_key, context, std::move(deliver));
    else
        deliver(placeholder_detail::sample(dataset_id));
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
