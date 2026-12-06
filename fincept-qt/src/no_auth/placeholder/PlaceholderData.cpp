#include "no_auth/placeholder/PlaceholderData.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonObject>
#include <QPointer>

namespace fincept::placeholder {
namespace {

QHash<QString, LiveFn>& live_sources() {
    static QHash<QString, LiveFn> sources;
    return sources;
}

QJsonDocument failure(const QString& code, const QString& message, const QString& source = {}) {
    QJsonObject envelope{{QStringLiteral("success"), false},
                         {QStringLiteral("code"), code},
                         {QStringLiteral("message"), message}};
    if (!source.isEmpty())
        envelope.insert(QStringLiteral("meta"), QJsonObject{{QStringLiteral("source"), source}});
    return QJsonDocument(envelope);
}

} // namespace

QJsonDocument unavailable(const QString& reason, const QString& source) {
    return failure(QStringLiteral("source_unavailable"),
                   QCoreApplication::translate("DataSources", "Unavailable — %1").arg(reason), source);
}

QJsonDocument request_error(const QString& message) {
    return failure(QStringLiteral("source_error"), message);
}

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

    const auto provider = live_sources().value(dataset_id);
    if (provider)
        provider(request_key, context, std::move(deliver));
    else
        deliver(unavailable(QCoreApplication::translate("DataSources", "No public source for %1.").arg(dataset_id)));
}

void register_live(const QString& dataset_id, LiveFn fn) {
    if (fn)
        live_sources().insert(dataset_id, std::move(fn));
    else
        live_sources().remove(dataset_id);
}

bool is_placeholder(const QString& source) {
    return source == QLatin1String("placeholder");
}

QString marker_text() {
    return QCoreApplication::translate("Placeholder", "PLACEHOLDER DATA — sample, not real");
}

} // namespace fincept::placeholder
