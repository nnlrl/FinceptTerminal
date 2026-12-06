#include "no_auth/placeholder/PlaceholderData.h"

#include <QFile>
#include <QJsonObject>
#include <QTimer>
#include <QtTest>

#include <memory>

using namespace fincept::placeholder;

class PlaceholderDataTest : public QObject {
    Q_OBJECT

  private slots:
    void app_request_does_not_serve_bundled_fixture() {
        QJsonObject envelope;
        answer(QStringLiteral("calendar.earnings"), QStringLiteral("/data/calendar/earnings"), this,
               [&](const QJsonDocument& result) { envelope = result.object(); });

        QVERIFY(envelope.isEmpty());
        QTRY_VERIFY(!envelope.isEmpty());
        QCOMPARE(envelope.value(QStringLiteral("success")), QJsonValue(false));
        QCOMPARE(envelope.value(QStringLiteral("code")).toString(), QStringLiteral("source_unavailable"));
        QVERIFY(!envelope.contains(QStringLiteral("data")));
    }

    void sample_resources_are_accessible_to_tests() {
        for (const QString& name : {QStringLiteral("data/calendar.earnings"),
                                    QStringLiteral("macro/macro.wgb.country-detail"),
                                    QStringLiteral("geo/maritime.area")}) {
            QFile fixture(QStringLiteral(":/no_auth/") + name + QStringLiteral(".json"));
            QVERIFY(fixture.open(QIODevice::ReadOnly));
            QVERIFY(QJsonDocument::fromJson(fixture.readAll()).object().value(QStringLiteral("data")).isObject());
        }
    }

    void queued_unavailable_precedes_a_synchronous_live_reply() {
        const QString dataset = QStringLiteral("test.synchronous.live");
        register_live(dataset, [](const QString&, const QObject*, Reply reply) { reply(QJsonDocument()); });
        QList<int> order;
        answer(QStringLiteral("calendar.earnings"), {}, this, [&](const QJsonDocument&) { order.append(1); });
        answer(dataset, {}, this, [&](const QJsonDocument&) { order.append(2); });
        register_live(dataset, {});
        QVERIFY(order.isEmpty());
        QTRY_COMPARE(order, (QList<int>{1, 2}));
    }

    void registered_source_receives_request_key() {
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

    void unknown_dataset_reports_unavailable() {
        QJsonObject result;
        answer(QStringLiteral("test.missing.placeholder"), QStringLiteral("/data/test/missing"), nullptr,
               [&](const QJsonDocument& reply) { result = reply.object(); });

        QVERIFY(result.isEmpty());
        QTRY_VERIFY(!result.isEmpty());
        QCOMPARE(result.value(QStringLiteral("success")), QJsonValue(false));
        QCOMPARE(result.value(QStringLiteral("message")).toString(),
                 QStringLiteral("Unavailable — No public source for test.missing.placeholder."));
    }

    void destroyed_context_suppresses_a_pending_unavailable_reply() {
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
