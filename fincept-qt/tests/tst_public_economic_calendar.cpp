#include "no_auth/data_sources/providers/EconomicCalendar.h"

#include <QFile>
#include <QtTest>

using namespace fincept::no_auth::data_sources;

namespace {

QJsonDocument recorded(const QString& path) {
    QFile file(QTest::qFindTestData(path.toLatin1().constData(), __FILE__, __LINE__));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument{};
}

QJsonObject find_event(const QJsonArray& events, const QString& name) {
    for (const auto& value : events) {
        if (value.toObject().value("event") == name)
            return value.toObject();
    }
    return {};
}

} // namespace

class TestPublicEconomicCalendar : public QObject {
    Q_OBJECT
  private slots:
    void forex_factory_preserves_units_and_week_coverage() {
        const auto feed = parse_forex_factory_calendar(recorded("data/economic_calendar/forex-factory.json"));
        QVERIFY(feed.is_ok());
        QCOMPARE(feed.value().first, QDate(2026, 12, 6));
        QCOMPARE(feed.value().last, QDate(2026, 12, 12));
        const auto result = economic_calendar_envelope(
            {feed.value()}, "/data/calendar/economic?country=JP&page_size=1", QDate(2026, 12, 5), QDate(2026, 12, 15))
                                .object();
        QVERIFY(result.value("success").toBool());
        const auto data = result.value("data").toObject();
        QCOMPARE(data.value("start_date").toString(), QStringLiteral("2026-12-06"));
        QCOMPARE(data.value("end_date").toString(), QStringLiteral("2026-12-12"));
        const auto event = data.value("events").toArray().at(0).toObject();
        QCOMPARE(event.value("event").toString(), QStringLiteral("Leading Indicators"));
        QCOMPARE(event.value("datetime").toString(), QStringLiteral("2026-12-07T05:00:00Z"));
        QCOMPARE(event.value("forecast").toString(), QStringLiteral("117.0%"));
        QCOMPARE(event.value("importance").toInt(), 1);
        QVERIFY(event.value("actual").isNull());
        QVERIFY(event.value("sentiment").toString().isEmpty());
        QVERIFY(result.value("meta").toObject().value("pagination").toObject().value("has_more").toBool());
        const auto out_of_range = economic_calendar_envelope(
            {feed.value()}, "/data/calendar/economic", QDate(2026, 12, 13), QDate(2026, 12, 15)).object();
        QCOMPARE(out_of_range.value("code").toString(), QStringLiteral("source_unavailable"));
        const auto high = economic_calendar_envelope(
            {feed.value()}, "/macro/upcoming-events?country=US&importance=3", QDate(2026, 12, 6), QDate(2026, 12, 12))
                              .object().value("data").toObject().value("events").toArray();
        QVERIFY(!high.isEmpty());
        for (const auto& item : high) {
            QCOMPARE(item.toObject().value("importance").toInt(), 3);
            QCOMPARE(item.toObject().value("country").toString(), QStringLiteral("US"));
        }
    }

    void nasdaq_uses_event_day_and_compares_reported_results() {
        const auto feed = parse_nasdaq_economic_calendar(recorded("data/economic_calendar/nasdaq-economic.json"),
                                                         QDate(2026, 12, 2));
        QVERIFY(feed.is_ok());
        const auto adp = find_event(feed.value().events, "ADP Nonfarm Employment Change");
        QCOMPARE(adp.value("datetime").toString(), QStringLiteral("2026-12-02T13:15:00Z"));
        QCOMPARE(adp.value("actual").toString(), QStringLiteral("76K"));
        QCOMPARE(adp.value("consensus").toString(), QStringLiteral("80K"));
        QCOMPARE(adp.value("sentiment").toString(), QStringLiteral("negative"));
        QVERIFY(adp.value("importance").isNull());
        QCOMPARE(find_event(feed.value().events, "Total Vehicle Sales").value("sentiment").toString(),
                 QStringLiteral("neutral"));
        QCOMPARE(find_event(feed.value().events, "Crude Oil Inventories").value("sentiment").toString(),
                 QStringLiteral("positive"));
        const auto japanese = find_event(feed.value().events, "Household Confidence");
        QCOMPARE(japanese.value("date").toString(), QStringLiteral("2026-12-02"));
        QCOMPARE(japanese.value("time").toString(), QStringLiteral("24H"));
        QVERIFY(japanese.value("datetime").toString().isEmpty());
    }

    void nasdaq_em_dash_means_no_reading_but_a_minus_sign_keeps_the_value() {
        const auto response = QJsonDocument::fromJson(R"({"status":{"rCode":200},"data":{"rows":[
            {"country":"United States","eventName":"Example","gmt":"09:00","actual":"—","consensus":"−1.2%"}]}})");
        const auto feed = parse_nasdaq_economic_calendar(response, QDate(2026, 6, 2));
        QVERIFY(feed.is_ok());
        const auto row = find_event(feed.value().events, "Example");
        QVERIFY(row.value("actual").isNull());
        QCOMPARE(row.value("consensus").toString(), QStringLiteral("−1.2%"));
    }

    void nasdaq_no_record_day_keeps_coverage_and_does_not_discard_other_days() {
        // Nasdaq's date parameter is one calendar day later than the events day.
        const QDate day(2026, 12, 12);
        const auto feed = parse_nasdaq_economic_calendar(recorded("data/economic_calendar/nasdaq-economic-empty.json"), day);
        QVERIFY(feed.is_ok());
        QCOMPARE(feed.value().first, day);
        QCOMPARE(feed.value().last, day);
        QVERIFY(feed.value().events.isEmpty());

        const QDate event_day(2026, 12, 2);
        const auto with_rows = parse_nasdaq_economic_calendar(recorded("data/economic_calendar/nasdaq-economic.json"),
                                                              event_day);
        QVERIFY(with_rows.is_ok());
        const auto merged = economic_calendar_envelope({with_rows.value(), feed.value()},
                                                       "/data/calendar/economic", event_day, day).object();
        QVERIFY(merged.value("success").toBool());
        const auto data = merged.value("data").toObject();
        QVERIFY(!data.value("events").toArray().isEmpty());
        QCOMPARE(data.value("end_date").toString(), QStringLiteral("2026-12-12"));
    }

    void nasdaq_null_data_requires_its_known_no_record_status() {
        const QDate day(2026, 12, 12);
        for (const char* body : {
                 R"({"data":null,"status":{"rCode":429,"bCodeMessage":[{"code":1002}]}})",
                 R"({"data":null,"status":{"rCode":200,"bCodeMessage":[{"code":999}]}})",
                 R"({"data":null,"status":{"rCode":200}})",
                 R"({"status":{"rCode":200,"bCodeMessage":[{"code":1002}]}})",
             }) {
            QVERIFY(parse_nasdaq_economic_calendar(QJsonDocument::fromJson(body), day).is_err());
        }
    }

    void china_filters_overseas_rows_and_keeps_provider_importance() {
        const auto feed = parse_china_economic_calendar(recorded("data/economic_calendar/china-economic-week.json"),
                                                        QDate(2026, 12, 1), QDate(2026, 12, 7));
        QVERIFY(feed.is_ok());
        QCOMPARE(feed.value().events.size(), 19);
        for (const auto& item : feed.value().events)
            QCOMPARE(item.toObject().value("country").toString(), QStringLiteral("CN"));
        const auto pmi = find_event(feed.value().events, QStringLiteral("11月RatingDog服务业PMI"));
        QCOMPARE(pmi.value("actual").toString(), QStringLiteral("51.4"));
        QCOMPARE(pmi.value("importance").toInt(), 2);
        QVERIFY(pmi.value("sentiment").toString().isEmpty());
        const auto reserves = find_event(feed.value().events, QStringLiteral("11月外汇储备(亿美元)"));
        QCOMPARE(reserves.value("importance").toInt(), 3);
        QCOMPARE(reserves.value("previous").toString(), QStringLiteral("34051.8 亿美元"));
    }

    void rejects_provider_errors_and_incompatible_units() {
        QVERIFY(parse_forex_factory_calendar(QJsonDocument(QJsonObject{})).is_err());
        QVERIFY(parse_nasdaq_economic_calendar(QJsonDocument(QJsonObject{}), QDate(2026, 12, 2)).is_err());
        QVERIFY(parse_china_economic_calendar(QJsonDocument(QJsonObject{}), QDate(2026, 12, 1), QDate(2026, 12, 7)).is_err());
        const auto response = QJsonDocument::fromJson(R"({"status":{"rCode":200},"data":{"rows":[
             {"country":"United States","eventName":"Example","gmt":"09:00","actual":"1.2M","consensus":"1190K"},
             {"country":"United States","eventName":"Example 2","gmt":"10:00","actual":"1.2%","consensus":"1.1M"}]}})");
        const auto feed = parse_nasdaq_economic_calendar(response, QDate(2026, 6, 2));
        QVERIFY(feed.is_ok());
        QCOMPARE(feed.value().events.at(0).toObject().value("datetime").toString(),
                 QStringLiteral("2026-06-02T14:00:00Z")); // provider offset stays UTC-05 in summer
        QCOMPARE(find_event(feed.value().events, "Example").value("sentiment").toString(), QStringLiteral("positive"));
        QVERIFY(find_event(feed.value().events, "Example 2").value("sentiment").toString().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPublicEconomicCalendar)
#include "tst_public_economic_calendar.moc"
