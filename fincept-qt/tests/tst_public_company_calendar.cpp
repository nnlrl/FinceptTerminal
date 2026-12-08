#include "no_auth/data_sources/providers/CompanyCalendar.h"

#include "services/fincept_data/FinceptDataParse.h"

#include <QFile>
#include <QTest>

using namespace fincept::no_auth::data_sources;
namespace fd = fincept::services::fincept_data;

namespace {

QJsonDocument recording(const char* name) {
    const auto path = QByteArray("data/company-calendar/") + name;
    QFile file(QTest::qFindTestData(path.constData(), __FILE__, __LINE__));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()) : QJsonDocument{};
}

} // namespace

class PublicCompanyCalendar : public QObject {
    Q_OBJECT

  private slots:
    void nasdaq_earnings_keep_release_dates_and_compute_surprises() {
        const auto result = parse_nasdaq_earnings(recording("nasdaq-earnings.json"));
        QVERIFY(result.is_ok());
        QVERIFY(!result.value().isEmpty());
        const auto report = result.value().first().toObject();
        QCOMPARE(report.value("symbol").toString(), QStringLiteral("RY"));
        QCOMPARE(report.value("date").toString(), QStringLiteral("2026-12-03"));
        QCOMPARE(report.value("eps_actual").toDouble(), 2.95);
        QCOMPARE(report.value("eps_estimate").toDouble(), 2.94);
        QVERIFY(qAbs(report.value("eps_surprise_pct").toDouble() - 0.340136) < 0.000001);
    }

    void earnings_filter_by_market_symbol_and_page_by_market_cap() {
        const auto china = parse_china_earnings(recording("china-earnings-q3.json"));
        QVERIFY(china.is_ok());
        const auto one = company_calendar_envelope(fd::CalendarKind::Earnings, china.value(),
                                                   QStringLiteral("https://test.invalid/calendar?market=cn&symbol=002107"),
                                                   QDate(2026, 10, 10), QDate(2026, 10, 10));
        const auto chinese = fd::parse_calendar(fd::CalendarKind::Earnings, one.object().value("data").toObject());
        QCOMPARE(chinese.events.size(), 1);
        QCOMPARE(chinese.events.first().release_date, QStringLiteral("2026-10-10"));
        QVERIFY(!chinese.events.first().when.isValid());

        const auto us = parse_nasdaq_earnings(recording("nasdaq-earnings.json"));
        QVERIFY(us.is_ok());
        const auto page = company_calendar_envelope(
            fd::CalendarKind::Earnings, us.value(),
            QStringLiteral("https://test.invalid/calendar?market=us&sort=market_cap&page=2&page_size=1"),
            QDate(2026, 12, 3), QDate(2026, 12, 3));
        const auto data = page.object().value("data").toObject();
        QCOMPARE(data.value("total_count").toInt(), 45);
        const auto events = data.value("events").toArray();
        QCOMPARE(events.size(), 1);
        QCOMPARE(events.first().toObject().value("symbol").toString(), QStringLiteral("TD"));
    }

    void earnings_leave_zero_missing_and_previous_year_estimates_unknown() {
        const auto result = parse_finnhub_earnings(QJsonDocument::fromJson(R"({
          "earningsCalendar": [
            {"symbol":"LOSS","date":"2026-12-03","epsEstimate":-2,"epsActual":-1,"hour":"amc"},
            {"symbol":"ZERO","date":"2026-12-03","epsEstimate":0,"epsActual":-1},
            {"symbol":"NEXT","date":"2026-12-03","epsEstimate":0.5,"epsActual":null}
          ]
        })"));
        QVERIFY(result.is_ok());
        QCOMPARE(result.value().size(), 3);
        QCOMPARE(result.value().at(0).toObject().value("eps_surprise_pct").toDouble(), 50.0);
        QVERIFY(result.value().at(1).toObject().value("eps_surprise_pct").isNull());
        QVERIFY(result.value().at(2).toObject().value("eps_surprise_pct").isNull());
        const auto weekend = parse_nasdaq_earnings(recording("nasdaq-earnings-weekend.json"));
        QVERIFY(weekend.is_ok());
        QVERIFY(weekend.value().isEmpty());
        QVERIFY(parse_nasdaq_earnings(QJsonDocument{}).is_err());
    }

    void a_shares_keep_disclosure_dates_and_unknown_eps() {
        const auto result = parse_china_earnings(recording("china-earnings-q3.json"));
        QVERIFY(result.is_ok());
        QVERIFY(!result.value().isEmpty());
        const auto report = result.value().at(0).toObject();
        QCOMPARE(report.value("symbol").toString(), QStringLiteral("002107.SZ"));
        QCOMPARE(report.value("date").toString(), QStringLiteral("2026-10-10"));
        QVERIFY(report.value("eps_actual").isNull());
        QVERIFY(report.value("eps_estimate").isNull());
        const auto not_yet_published = parse_china_earnings(recording("china-earnings-q4.json"));
        QVERIFY(not_yet_published.is_ok());
        QVERIFY(not_yet_published.value().isEmpty());
    }

    void ipos_distinguish_price_ranges_and_status_dates() {
        const auto result = parse_nasdaq_ipos(recording("nasdaq-ipo.json"));
        QVERIFY(result.is_ok());
        QCOMPARE(result.value().size(), 5);
        const auto priced = result.value().first().toObject();
        QCOMPARE(priced.value("symbol").toString(), QStringLiteral("RACV"));
        QCOMPARE(priced.value("date").toString(), QStringLiteral("2026-12-02"));
        QCOMPARE(priced.value("offer_price").toDouble(), 10.0);
        QCOMPARE(priced.value("shares").toDouble(), 6'200'000.0);
        const auto filed = result.value().at(1).toObject();
        QCOMPARE(filed.value("deal_type").toString(), QStringLiteral("Filed"));
        QCOMPARE(filed.value("date").toString(), QStringLiteral("2026-12-02"));
        const auto withdrawn = result.value().at(2).toObject();
        QCOMPARE(withdrawn.value("deal_type").toString(), QStringLiteral("Withdrawn"));
        QCOMPARE(withdrawn.value("date").toString(), QStringLiteral("2026-12-03"));
        QCOMPARE(withdrawn.value("filing_date").toString(), QStringLiteral("2024-05-13"));
        const auto result2 = parse_nasdaq_ipos(QJsonDocument::fromJson(R"({
          "data": {"priced":{"rows":null},"filed":{"rows":null},"withdrawn":{"rows":null},
          "upcoming":{"upcomingTable":{"rows":[
            {"proposedTickerSymbol":"RNG","companyName":"Example","expectedPriceDate":"12/8/2026",
             "proposedSharePrice":"$12.50 – $15.00"},
            {"proposedTickerSymbol":"ONE","companyName":"Example","expectedPriceDate":"12/9/2026",
             "proposedSharePrice":"$19.00"},
            {"proposedTickerSymbol":"TBD","companyName":"Example","expectedPriceDate":"TBD"}
          ]}}}
        })"));
        QVERIFY(result2.is_ok());
        QCOMPARE(result2.value().size(), 2);
        const auto range = result2.value().first().toObject();
        QCOMPARE(range.value("price_from").toDouble(), 12.50);
        QCOMPARE(range.value("price_to").toDouble(), 15.0);
        QVERIFY(range.value("offer_price").isNull());
        const auto single = result2.value().at(1).toObject();
        QCOMPARE(single.value("price_from").toDouble(), 19.0);
        QCOMPARE(single.value("price_to").toDouble(), 19.0);
    }

    void splits_show_effective_date_and_unknown_optionability() {
        const auto result = parse_nasdaq_splits(recording("nasdaq-splits.json"));
        QVERIFY(result.is_ok());
        QVERIFY(!result.value().isEmpty());
        const auto data = QJsonObject{{"events", result.value()}};
        const auto decoded = fd::parse_calendar(fd::CalendarKind::Splits, data);
        const auto& forward = decoded.events.first();
        QCOMPARE(forward.symbol, QStringLiteral("GLTR"));
        QCOMPARE(forward.when.date(), QDate(2026, 12, 21));
        QCOMPARE(forward.new_shares, 10.0);
        QCOMPARE(forward.old_shares, 1.0);
        QVERIFY(!forward.optionable.has_value());
        const auto& reverse = decoded.events.last();
        QCOMPARE(reverse.symbol, QStringLiteral("FCHL"));
        QCOMPARE(reverse.new_shares, 1.0);
        QCOMPARE(reverse.old_shares, 200.0);
    }
};

QTEST_GUILESS_MAIN(PublicCompanyCalendar)
#include "tst_public_company_calendar.moc"
