#include "no_auth/placeholder/PlaceholderData.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QtTest>

#include <memory>

using namespace fincept::placeholder;

class PlaceholderDataTest : public QObject {
    Q_OBJECT

  private slots:
    void sample_expands_dates_and_identifies_its_source() {
        bool answered = false;
        QJsonObject envelope;
        const QDate today = QDate::currentDate();
        answer(QStringLiteral("calendar.earnings"), QStringLiteral("/data/calendar/earnings"), this,
               [&](const QJsonDocument& result) {
                   envelope = result.object();
                   answered = true;
               });

        QVERIFY(!answered);
        QTRY_VERIFY(answered);
        QVERIFY(envelope.value(QStringLiteral("success")).toBool());
        const QJsonObject meta = envelope.value(QStringLiteral("meta")).toObject();
        QCOMPARE(meta.value(QStringLiteral("source")).toString(), QStringLiteral("placeholder"));
        QVERIFY(is_placeholder(meta.value(QStringLiteral("source")).toString()));
        QVERIFY(meta.value(QStringLiteral("source_name")).toString().contains(QStringLiteral("PLACEHOLDER")));
        const QJsonObject data = envelope.value(QStringLiteral("data")).toObject();
        QCOMPARE(data.value(QStringLiteral("start_date")).toString(), today.toString(Qt::ISODate));
        const QJsonObject first = data.value(QStringLiteral("events")).toArray().at(0).toObject();
        QCOMPARE(first.value(QStringLiteral("datetime")).toString(),
                 today.addDays(1).toString(Qt::ISODate) + QStringLiteral("T21:30:00Z"));
        QVERIFY(first.value(QStringLiteral("eps_estimate")).isDouble());
    }

    void registered_source_receives_request_key_and_replaces_sample() {
        const QString dataset = QStringLiteral("calendar.earnings");
        const QString key = QStringLiteral("/data/calendar/earnings?symbol=SOL");
        const QJsonObject live_envelope{{QStringLiteral("success"), true},
                                        {QStringLiteral("data"), QJsonObject{{QStringLiteral("symbol"),
                                                                              QStringLiteral("SOL")}}},
                                        {QStringLiteral("meta"), QJsonObject{{QStringLiteral("source"),
                                                                              QStringLiteral("public-feed")}}}};
        QString provider_key;
        register_live(dataset, [&](const QString& received_key, const QObject*, Reply reply) {
            provider_key = received_key;
            reply(QJsonDocument(live_envelope));
        });
        QJsonObject result;
        answer(dataset, key, this, [&](const QJsonDocument& reply) { result = reply.object(); });
        register_live(dataset, {});

        QVERIFY(result.isEmpty());
        QTRY_COMPARE(result, live_envelope);
        QCOMPARE(provider_key, key);
        const QJsonObject meta = result.value(QStringLiteral("meta")).toObject();
        QVERIFY(!is_placeholder(meta.value(QStringLiteral("source")).toString()));
    }

    void unknown_dataset_reports_missing_sample() {
        QJsonObject result;
        answer(QStringLiteral("test.missing.placeholder"), QStringLiteral("/data/test/missing"), nullptr,
               [&](const QJsonDocument& reply) { result = reply.object(); });

        QVERIFY(result.isEmpty());
        QTRY_VERIFY(!result.isEmpty());
        QCOMPARE(result.value(QStringLiteral("success")), QJsonValue(false));
        QCOMPARE(result.value(QStringLiteral("message")).toString(),
                 QStringLiteral("No placeholder sample for test.missing.placeholder yet."));
    }

    void destroyed_context_suppresses_queued_live_reply() {
        const QString dataset = QStringLiteral("test.live");
        Reply pending;
        register_live(dataset, [&](const QString&, const QObject*, Reply reply) { pending = std::move(reply); });
        auto context = std::make_unique<QObject>();
        bool answered = false;
        answer(dataset, QString(), context.get(), [&](const QJsonDocument&) { answered = true; });
        register_live(dataset, {});
        QVERIFY(pending);

        pending(QJsonDocument(QJsonObject{{QStringLiteral("success"), false}}));
        context.reset();
        bool drained = false;
        QTimer::singleShot(0, this, [&] { drained = true; });
        QTRY_VERIFY(drained);
        QVERIFY(!answered);
    }
};

QTEST_GUILESS_MAIN(PlaceholderDataTest)
#include "tst_placeholder_data.moc"
