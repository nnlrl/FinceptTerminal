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

    void calendar_sample_honors_date_and_symbol() {
        const QString dataset = QStringLiteral("calendar.earnings");
        const QString path = QStringLiteral("/data/calendar/earnings");
        const QDate day = QDate::currentDate().addDays(1);
        const QString date = day.toString(Qt::ISODate);
        const QString range = QStringLiteral("?start_date=%1&end_date=%1&symbol=").arg(date);
        QJsonObject matching;
        QJsonObject excluded;
        answer(dataset, path + range + QStringLiteral("AAPL"), this,
               [&](const QJsonDocument& r) { matching = r.object(); });
        answer(dataset, path + range + QStringLiteral("MSFT"), this,
               [&](const QJsonDocument& r) { excluded = r.object(); });
        QTRY_VERIFY(!matching.isEmpty() && !excluded.isEmpty());
        const auto rows = [](const QJsonObject& result) {
            return result.value(QStringLiteral("data")).toObject().value(QStringLiteral("events")).toArray();
        };
        QCOMPARE(rows(matching).size(), 1);
        QCOMPARE(rows(matching).at(0).toObject().value(QStringLiteral("symbol")).toString(), QStringLiteral("AAPL"));
        QVERIFY(rows(excluded).isEmpty());
        QVERIFY(is_placeholder(
            excluded.value(QStringLiteral("meta")).toObject().value(QStringLiteral("source")).toString()));
    }

    void country_details_do_not_substitute_us_for_germany() {
        QJsonObject result;
        answer(QStringLiteral("macro.wgb.country-detail"), QStringLiteral("/macro/wgb/country-detail?country=DE"), this,
               [&](const QJsonDocument& r) { result = r.object(); });
        QTRY_VERIFY(!result.isEmpty());
        QVERIFY(!result.value(QStringLiteral("success")).toBool());
        QVERIFY(result.value(QStringLiteral("message")).toString().contains(QStringLiteral("United States")));
    }

    void queued_sample_precedes_a_synchronous_live_reply() {
        const QString dataset = QStringLiteral("test.synchronous.live");
        register_live(dataset, [](const QString&, const QObject*, Reply reply) { reply(QJsonDocument()); });
        QList<int> order;
        answer(QStringLiteral("calendar.earnings"), {}, this, [&](const QJsonDocument&) { order.append(1); });
        answer(dataset, {}, this, [&](const QJsonDocument&) { order.append(2); });
        register_live(dataset, {});
        QVERIFY(order.isEmpty());
        QTRY_COMPARE(order, (QList<int>{1, 2}));
    }

    void geo_and_maritime_replies_identify_samples_and_live_sources() {
        for (const QString& dataset : {QStringLiteral("geopolitics.events"), QStringLiteral("geopolitics.countries"),
                                       QStringLiteral("maritime.area")}) {
            QString source;
            bool has_rows = false;
            answer(dataset, {}, this, [&](const QJsonDocument& result) {
                source =
                    result.object().value(QStringLiteral("meta")).toObject().value(QStringLiteral("source")).toString();
                has_rows = !result.object().value(QStringLiteral("data")).toObject().isEmpty();
            });
            QTRY_VERIFY(is_placeholder(source));
            QVERIFY(has_rows);

            const QJsonObject meta{{QStringLiteral("source"), QStringLiteral("fixture-live-feed")}};
            const QJsonObject live{{QStringLiteral("success"), true}, {QStringLiteral("meta"), meta}};
            register_live(dataset,
                          [&live](const QString&, const QObject*, Reply reply) { reply(QJsonDocument(live)); });
            source.clear();
            answer(dataset, {}, this, [&](const QJsonDocument& result) {
                source =
                    result.object().value(QStringLiteral("meta")).toObject().value(QStringLiteral("source")).toString();
            });
            register_live(dataset, {});
            QTRY_COMPARE(source, QStringLiteral("fixture-live-feed"));
            QVERIFY(!is_placeholder(source));
        }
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

    void destroyed_context_suppresses_a_pending_sample() {
        const QString dataset = QStringLiteral("calendar.earnings");
        auto context = std::make_unique<QObject>();
        bool cancelled_answered = false;
        bool following_answered = false;
        answer(dataset, {}, context.get(), [&](const QJsonDocument&) { cancelled_answered = true; });
        context.reset();
        answer(dataset, {}, this, [&](const QJsonDocument&) { following_answered = true; });
        QTRY_VERIFY(following_answered);
        QVERIFY(!cancelled_answered);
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
