// PlaceholderData.cpp — PROTOTYPE for NNL-125, not built. See the header.
#include "services/placeholder/PlaceholderData.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>

namespace fincept::placeholder {

namespace {

QHash<QString, LiveFn>& live_sources() {
    static QHash<QString, LiveFn> m;
    return m;
}

/// "@D+3" → today + 3 days (YYYY-MM-DD); "@D-380" etc. Keeps samples current.
QByteArray shift_dates(QByteArray raw) {
    static const QRegularExpression re(QStringLiteral("@D([+-]\\d+)"));
    QString text = QString::fromUtf8(raw);
    const QDate today = QDate::currentDate();
    QString out;
    qsizetype last = 0;
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        out += today.addDays(m.captured(1).toInt()).toString(Qt::ISODate);
        last = m.capturedEnd();
    }
    out += text.mid(last);
    return out.toUtf8();
}

QJsonDocument sample(const QString& dataset_id) {
    QFile f(QStringLiteral(":/placeholder/%1.json").arg(dataset_id));
    if (!f.open(QIODevice::ReadOnly)) {
        return QJsonDocument(QJsonObject{
            {QStringLiteral("success"), false},
            {QStringLiteral("message"), QStringLiteral("No placeholder sample for %1 yet.").arg(dataset_id)}});
    }
    QJsonObject env = QJsonDocument::fromJson(shift_dates(f.readAll())).object();
    // The marker is stamped here, not in each file, so no sample can forget it.
    QJsonObject meta = env.value(QStringLiteral("meta")).toObject();
    meta.insert(QStringLiteral("source"), QString::fromLatin1(kSourceId));
    meta.insert(QStringLiteral("source_name"), marker_text());
    meta.insert(QStringLiteral("as_of"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    meta.insert(QStringLiteral("max_age_seconds"), 24 * 3600); // free: never "out of date"
    env.insert(QStringLiteral("meta"), meta);
    return QJsonDocument(env);
}

} // namespace

void answer(const QString& dataset_id, const QString& request_key, const QObject* context, Reply reply) {
    if (const auto it = live_sources().constFind(dataset_id); it != live_sources().constEnd()) {
        (*it)(request_key, context, std::move(reply));
        return;
    }
    QPointer<const QObject> guard = context;
    const bool scoped = context != nullptr;
    QTimer::singleShot(0, qApp, [=]() {
        if (scoped && !guard)
            return;
        reply(sample(dataset_id));
    });
}

void register_live(const QString& dataset_id, LiveFn fn) { live_sources().insert(dataset_id, std::move(fn)); }

bool is_placeholder(const QString& meta_source) { return meta_source == QLatin1String(kSourceId); }

QString marker_text() {
    return QCoreApplication::translate("Placeholder", "PLACEHOLDER DATA — sample, not real");
}

} // namespace fincept::placeholder
