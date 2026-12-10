#include "services/equity_market_data/ChinaTradeArchiveFeed.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimeZone>
#include <QtEndian>
#include <QtTest/QtTest>

using namespace fincept;
using namespace fincept::services::equity;

namespace {

const QDate kDate(2026, 12, 10);
QByteArray daily_bar(QString session = "2026-12-10", QString snapshot = "20261210161500", QString volume = "13.000",
                    QString after_volume = "6", QString after_amount = "0.7254") {
    QJsonArray quote;
    for (int i = 0; i < 60; ++i)
        quote.append(QString());
    quote[2] = QStringLiteral("000001");
    quote[4] = QStringLiteral("12.08");
    quote[6] = volume.section('.', 0, 0);
    quote[30] = snapshot;
    quote[58] = after_amount;
    quote[59] = after_volume;
    const QJsonArray bar{session, "12.04", "12.09", "12.12", "11.99", volume};
    const QJsonObject stock{{"day", QJsonArray{bar}}, {"qt", QJsonObject{{"sz000001", quote}}}};
    const QJsonObject response{{"code", 0}, {"data", QJsonObject{{"sz000001", stock}}}};
    return QJsonDocument(response).toJson(QJsonDocument::Compact);
}


QByteArray frame(QByteArray payload, bool compressed = false) {
    const auto expanded = static_cast<quint16>(payload.size());
    if (compressed)
        payload = qCompress(payload).mid(4);
    QByteArray result = QByteArray::fromHex("b1cb74001c0130010000b50f00000000");
    qToLittleEndian(static_cast<quint16>(payload.size()), result.data() + 12);
    qToLittleEndian(expanded, result.data() + 14);
    return result + payload;
}

// Provider pages run newest to oldest, with records in chronological order within each page.
const QByteArray kLatestPage = frame(QByteArray::fromHex(
    "0300ae474141"  // 3 rows, previous close 12.08
    "8403b912040100" // 15:00, 12.09, four lots, sell
    "840300040100"   // identical print in same minute
    "890300060500"), true); // 15:05, after-hours fixed-price print
const QByteArray kFirstPage = frame(QByteArray::fromHex(
    "0300ae474141"
    "3502b512050200" // 09:25, 12.05, five lots, auction
    "430200000800"   // 09:39, zero volume
    "840304000800")); // 15:00, 12.09, zero volume
const QByteArray kTerminal = frame(QByteArray::fromHex("0000ae474141"));

} // namespace

class ChinaTradeArchiveFeedTest : public QObject {
    Q_OBJECT

  private slots:
    void complete_dated_tape_preserves_identical_prints() {
        QList<QByteArray> requests;
        QList<QByteArray> replies{kLatestPage, kFirstPage, kTerminal};
        const auto final_witness = daily_bar("2026-12-10", "20261210153100");
        const auto result = verify_china_trade_session("000001.SZ", kDate, final_witness,
            [&](const QByteArray& request) {
                requests.append(request);
                return Result<QByteArray>::ok(replies.takeFirst());
            });
        QVERIFY2(result.is_ok(), result.is_err() ? result.error().c_str() : "");
        QCOMPARE(requests, (QList<QByteArray>{
            QByteArray::fromHex("0c013001000112001200b50f5a29350100003030303030310000b004"),
            QByteArray::fromHex("0c013001000112001200b50f5a29350100003030303030310300b004"),
            QByteArray::fromHex("0c013001000112001200b50f5a29350100003030303030310600b004")}));
        QCOMPARE(result.value().date, kDate);
        const auto& trades = result.value().trades;
        QCOMPARE(trades.size(), 4);
        QCOMPARE(trades.front().price, 12.05);
        QCOMPARE(trades.front().amount, 5.);
        QCOMPARE(trades.at(1).price, 12.09);
        QCOMPARE(trades.at(1).amount, 4.);
        QCOMPARE(trades.at(1).timestamp, trades.at(2).timestamp);
        QVERIFY(trades.at(1).id != trades.at(2).id);
        QCOMPARE(trades.at(1).source, QStringLiteral("TongDaXin"));
        QCOMPARE(trades.back().price, 12.09);
        QCOMPARE(trades.back().amount, 6.);
        QVERIFY(trades.back().side.isEmpty());
        const QTimeZone shanghai("Asia/Shanghai");
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(trades.front().timestamp, shanghai),
                 QDateTime(kDate, QTime(9, 25), shanghai));
    }

    void rejects_wrong_or_premature_witness_before_requesting_pages() {
        const auto verify = [](const QByteArray& witness) {
            return verify_china_trade_session("000001.SZ", kDate, witness, [](const QByteArray&) {
                QTest::qFail("An unverified trading day must not fetch pages", __FILE__, __LINE__);
                return Result<QByteArray>::err("unexpected request");
            });
        };
        QVERIFY(verify(daily_bar("2026-12-09")).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261209161500")).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210152959")).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210153000")).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210153059")).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210161500", "13.000", "", "")).is_err());
        auto adjusted = daily_bar();
        adjusted.replace("\"day\"", "\"qfqday\"");
        QVERIFY(verify(adjusted).is_err());
    }

    void refuses_unproven_coverage_and_partial_history() {
        auto verify = [](const QByteArray& witness, QList<QByteArray> replies) {
            return verify_china_trade_session("000001.SZ", kDate, witness, [&](const QByteArray&) {
                return replies.isEmpty() ? Result<QByteArray>::err("provider disconnected")
                                         : Result<QByteArray>::ok(replies.takeFirst());
            });
        };
        QVERIFY(verify(daily_bar("2026-12-10", "20261210161500", "14.000"),
                       {kLatestPage, kFirstPage, kTerminal}).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210161500", "13.000", "7"),
                       {kLatestPage, kFirstPage, kTerminal}).is_err());
        QVERIFY(verify(daily_bar("2026-12-10", "20261210161500", "13.000", "6", "0.7255"),
                       {kLatestPage, kFirstPage, kTerminal}).is_err());
        QVERIFY(verify(daily_bar(), {kLatestPage, kFirstPage}).is_err());
        QVERIFY(verify(daily_bar(), {kFirstPage, kLatestPage, kTerminal}).is_err());
        QVERIFY(verify(daily_bar(), {kTerminal}).is_err());
    }

    void bounds_broken_frames_and_unending_history() {
        QByteArray truncated = kLatestPage.chopped(1);
        auto invalid_compression = kLatestPage;
        invalid_compression[14] = char(3);
        invalid_compression[15] = char(0);
        const QList<QByteArray> malformed{
            truncated, invalid_compression,
            frame(QByteArray::fromHex("0100ae4741418403808080808080")), // unterminated delta
            frame(QByteArray::fromHex("b104ae474141")), // over the requested page size
            frame(QByteArray::fromHex("0000ae47414100")) // malformed terminal page
        };
        for (const auto& reply : malformed) {
            int calls = 0;
            const auto result = verify_china_trade_session("000001.SZ", kDate, daily_bar(), [&](const QByteArray&) {
                ++calls;
                return Result<QByteArray>::ok(reply);
            });
            QVERIFY(result.is_err());
            QCOMPARE(calls, 1);
        }

        int calls = 0;
        const auto endless = verify_china_trade_session("000001.SZ", kDate, daily_bar(), [&](const QByteArray&) {
            ++calls;
            QByteArray bytes = QByteArray::fromHex("0100ae4741418403b912010100");
            bytes.back() = char(calls);
            return Result<QByteArray>::ok(frame(bytes));
        });
        QVERIFY(endless.is_err());
        QVERIFY(calls > 1 && calls <= 24);
    }

};

QTEST_GUILESS_MAIN(ChinaTradeArchiveFeedTest)
#include "tst_china_trade_archive_feed.moc"
