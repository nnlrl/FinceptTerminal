#include "services/equity_market_data/ChinaEquityFeed.h"

#include "core/instrument/Instrument.h"
#include "core/market/MarketSessions.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimeZone>
#include <QTimer>
#include <QUrlQuery>

#include <cmath>

namespace fincept::services::equity {
namespace {

constexpr int kMaxBodyBytes = 1024 * 1024;
constexpr int kRequestDeadlineMs = 6000;
const QTimeZone kShanghai("Asia/Shanghai");

bool is_shanghai(const QString& symbol) {
    return symbol.endsWith(".SS");
}

QString tencent_key(const QString& symbol) {
    return (is_shanghai(symbol) ? "sh" : "sz") + symbol.left(6);
}

namespace market = core::market;


constexpr int kMaxDataAgeSeconds = 90;
constexpr int kFutureToleranceSeconds = 5;

const market::Venue* china_venue(const QString& symbol) {
    if (china_equity_symbol(symbol).isEmpty())
        return nullptr;
    return market::venue_for_symbol(symbol);
}

bool valid_nonnegative(double n) {
    return std::isfinite(n) && n >= 0.0;
}

} // namespace

QString china_equity_symbol(const QString& input) {
    const auto text = input.trimmed().toUpper();
    static const QRegularExpression suffix(QStringLiteral("^([0-9]{6})\\.(SS|SH|SZ)$"));
    static const QRegularExpression prefix(QStringLiteral("^(SH|SS|SZ|SSE|SZSE)[.:]?([0-9]{6})$"));
    const auto after = suffix.match(text);
    const auto before = prefix.match(text);
    const auto code = after.hasMatch() ? after.captured(1) : before.captured(2);
    const auto exchange = after.hasMatch() ? after.captured(2) : before.captured(1);
    const bool sh = exchange == "SS" || exchange == "SH" || exchange == "SSE";
    // A venue suffix is also used for indices, ETFs, and B-shares. Only listed
    // A-share code ranges belong to this feed.
    const bool listed = sh ? code.startsWith('6')
                           : (code.startsWith("000") || code.startsWith("001") || code.startsWith("002") ||
                              code.startsWith("003") || code.startsWith("300") || code.startsWith("301") ||
                              code.startsWith("302"));
    return listed ? code + (sh ? ".SS" : ".SZ") : QString();
}

QString china_equity_symbol(const core::instrument::Instrument& instrument) {
    using core::instrument::AssetClass;
    if (instrument.asset_class != AssetClass::Equity && instrument.asset_class != AssetClass::Unknown)
        return {};
    if (const auto symbol = china_equity_symbol(instrument.symbol); !symbol.isEmpty())
        return symbol;
    if (instrument.venue == "SSE" || instrument.venue == "SZSE")
        return china_equity_symbol(instrument.venue + ':' + instrument.symbol);
    return {};
}

const ChinaEquityChannelSpec& china_equity_channel_spec(ChinaEquityChannel channel) {
    static constexpr ChinaEquityChannelSpec trades{"eastmoney", "equity.trades", "trades", 5000};
    static constexpr ChinaEquityChannelSpec book{"tencent", "equity.orderbook", "orderbook", 3000};
    return channel == ChinaEquityChannel::Trades ? trades : book;
}

QString china_equity_topic(ChinaEquityChannel channel, const QString& symbol) {
    const auto& spec = china_equity_channel_spec(channel);
    return QStringLiteral("ws:%1:%2:%3").arg(QLatin1String(spec.source), QLatin1String(spec.topic_channel), symbol);
}

QString china_equity_label(ChinaEquityChannel channel) {
    const auto cadence = china_equity_channel_spec(channel).poll_interval_ms / 1000;
    return (channel == ChinaEquityChannel::Trades
                ? QCoreApplication::translate("ChinaEquityFeed",
                                               "Eastmoney · Split trades · Polls every %1 s · Lots · Shanghai time · Trade date unavailable")
                : QCoreApplication::translate("ChinaEquityFeed",
                                               "Tencent · Five-level snapshot · Polls every %1 s · Size in lots")).arg(cadence);
}

Result<CnTradeSnapshot> parse_eastmoney_trades(const QByteArray& response, const QString& symbol) {
    using Reply = Result<CnTradeSnapshot>;
    const auto doc = QJsonDocument::fromJson(response);
    const auto object = doc.object();
    const auto data = object.value("data").toObject();
    const auto details = data.value("details");
    if (object.value("rc").toInt(-1) != 0 || data.value("code").toString() != symbol.left(6) ||
        data.value("market").toInt(-1) != (is_shanghai(symbol) ? 1 : 0) || !details.isArray())
        return Reply::err(
            QCoreApplication::translate("ChinaEquityFeed",
                                        "Eastmoney did not return a valid split-trade snapshot for this symbol.")
                .toStdString());

    CnTradeSnapshot snapshot;
    const auto rows = details.toArray();
    snapshot.trades.reserve(rows.size());
    for (const auto& row : rows) {
        const auto fields = row.toString().split(',');
        if (fields.size() != 5)
            return Reply::err(
                QCoreApplication::translate("ChinaEquityFeed", "Eastmoney returned an invalid split-trade row.")
                    .toStdString());
        const auto time = QTime::fromString(fields[0], "HH:mm:ss");
        bool price_ok = false;
        bool volume_ok = false;
        const double price = fields[1].toDouble(&price_ok);
        const double lots = fields[2].toDouble(&volume_ok);
        if (!time.isValid() || (!snapshot.trades.isEmpty() && time < snapshot.trades.last().exchange_time) ||
            !price_ok || !valid_nonnegative(price) || price == 0 || !volume_ok || !valid_nonnegative(lots))
            return Reply::err(QCoreApplication::translate(
                                  "ChinaEquityFeed", "Eastmoney returned invalid split-trade time, price, or size.")
                                  .toStdString());
        const auto flow = fields[4];
        const QString side = flow == "2" ? QStringLiteral("buy") : flow == "1" ? QStringLiteral("sell") : QString();
        snapshot.trades.append({time, price, lots, side});
    }
    return Reply::ok(std::move(snapshot));
}

Result<CnBookSnapshot> parse_tencent_book(const QByteArray& response, const QString& symbol) {
    using Reply = Result<CnBookSnapshot>;
    // The company's name is GBK. Every field consumed here is ASCII.
    const auto prefix = "v_" + tencent_key(symbol).toLatin1() + "=\"";
    const auto trimmed = response.trimmed();
    const auto end = trimmed.indexOf('"', prefix.size());
    if (!trimmed.startsWith(prefix) || end < 0)
        return Reply::err(
            QCoreApplication::translate("ChinaEquityFeed", "Tencent did not return a quote for this symbol.")
                .toStdString());
    const auto fields = QString::fromLatin1(trimmed.sliced(prefix.size(), end - prefix.size())).split('~');
    if (fields.size() <= 30 || fields[2] != symbol.left(6))
        return Reply::err(
            QCoreApplication::translate("ChinaEquityFeed", "Tencent returned an invalid five-level snapshot.")
                .toStdString());

    const auto date = QDate::fromString(fields[30].left(8), "yyyyMMdd");
    const auto time = QTime::fromString(fields[30].mid(8), "HHmmss");
    if (!date.isValid() || !time.isValid() || fields[30].size() != 14)
        return Reply::err(
            QCoreApplication::translate("ChinaEquityFeed", "Tencent did not include a valid quote timestamp.")
                .toStdString());

    CnBookSnapshot snapshot;
    snapshot.exchange_timestamp = QDateTime(date, time, kShanghai);
    auto& book = snapshot.book;
    book.symbol = symbol;
    book.source = QLatin1String(china_equity_channel_spec(ChinaEquityChannel::Book).source);
    book.size_unit = "lots";
    book.depth = 5;
    for (auto* levels : {&book.bids, &book.asks}) {
        const int start = levels == &book.bids ? 9 : 19;
        for (int level = 0; level < 5; ++level) {
            bool price_ok = false;
            bool size_ok = false;
            const double price = fields[start + level * 2].toDouble(&price_ok);
            const double lots = fields[start + level * 2 + 1].toDouble(&size_ok);
            if (!price_ok || !size_ok || !valid_nonnegative(price) || !valid_nonnegative(lots) ||
                (price == 0 && lots > 0))
                return Reply::err(QCoreApplication::translate("ChinaEquityFeed",
                                                              "Tencent did not include all five bid and ask fields.")
                                      .toStdString());
            if (price > 0 && lots > 0)
                levels->append({price, lots});
        }
    }
    if (!book.bids.isEmpty())
        book.best_bid = book.bids.first().first;
    if (!book.asks.isEmpty())
        book.best_ask = book.asks.first().first;
    if (book.best_bid > 0 && book.best_ask > 0) {
        book.spread = book.best_ask - book.best_bid;
        book.spread_pct = 100 * book.spread / book.best_bid;
    }
    return Reply::ok(std::move(snapshot));
}

bool china_equity_session_open(const QString& symbol, const QDateTime& now) {
    const auto* venue = china_venue(symbol);
    return venue && now.isValid() && market::session_status(*venue, now).state == market::SessionState::Open;
}

QString china_equity_session_status(const QString& symbol, const QDateTime& now) {
    const auto* venue = china_venue(symbol);
    if (!venue)
        return QCoreApplication::translate("ChinaEquityFeed",
                                           "Choose a Shanghai or Shenzhen A-share symbol. Beijing is unavailable.");
    const auto state = market::session_status(*venue, now).state;
    return state == market::SessionState::Open ? QString()
           : state == market::SessionState::Lunch
               ? QCoreApplication::translate("ChinaEquityFeed", "A-share lunch break · polling paused")
           : state == market::SessionState::Holiday
               ? QCoreApplication::translate("ChinaEquityFeed", "A-share market holiday · polling paused")
               : QCoreApplication::translate("ChinaEquityFeed", "A-share market closed · polling paused");
}

Result<CnTradeSnapshot> china_live_trades(CnTradeSnapshot snapshot, const QDateTime& now) {
    using Reply = Result<CnTradeSnapshot>;
    if (!now.isValid())
        return Reply::err(QCoreApplication::translate("ChinaEquityFeed",
                                                      "Eastmoney split-trade snapshot has an invalid observation time.")
                              .toStdString());
    if (!snapshot.trades.isEmpty()) {
        const auto latest = snapshot.trades.last().exchange_time;
        if (!latest.isValid() || now.toTimeZone(kShanghai).time().msecsTo(latest) > kFutureToleranceSeconds * 1000)
            return Reply::err(QCoreApplication::translate("ChinaEquityFeed",
                                                          "Eastmoney split trades are ahead of the Shanghai clock.")
                                  .toStdString());
    }
    snapshot.observed_at = now;
    return Reply::ok(std::move(snapshot));
}

Result<trading::OrderBookData> china_live_book(CnBookSnapshot snapshot, const QDateTime& now) {
    using Reply = Result<trading::OrderBookData>;
    const auto age = snapshot.exchange_timestamp.secsTo(now);
    if (!snapshot.exchange_timestamp.isValid() || !now.isValid() ||
        snapshot.exchange_timestamp.date() != now.toTimeZone(kShanghai).date() ||
        age > kMaxDataAgeSeconds || age < -kFutureToleranceSeconds)
        return Reply::err(
            QCoreApplication::translate("ChinaEquityFeed", "Tencent five-level snapshot is stale.").toStdString());
    return Reply::ok(std::move(snapshot.book));
}

ChinaEquityFeed::ChinaEquityFeed(QObject* parent) : QObject(parent) {}

QNetworkReply* ChinaEquityFeed::request_recent_trades(const QString& symbol, TradesReply callback) {
    QUrl url("https://push2.eastmoney.com/api/qt/stock/details/get");
    url.setQuery(QUrlQuery({{"pos", "-80"}, {"secid", (is_shanghai(symbol) ? "1." : "0.") + symbol.left(6)},
                            {"fields1", "f1,f2,f3,f4"}, {"fields2", "f51,f52,f53,f54,f55"},
                            {"ut", "7eea3edcaed734bea9cbfc24409ed989"}, {"fltt", "2"}}));
    return request(url, "https://quote.eastmoney.com/", [symbol, callback = std::move(callback)](auto bytes) {
        callback(bytes.is_ok() ? parse_eastmoney_trades(bytes.value(), symbol)
                               : Result<CnTradeSnapshot>::err(bytes.error()));
    });
}

QNetworkReply* ChinaEquityFeed::request_order_book(const QString& symbol, BookReply callback) {
    const QUrl url("https://qt.gtimg.cn/q=" + tencent_key(symbol));
    return request(url, "https://gu.qq.com/", [symbol, callback = std::move(callback)](auto bytes) {
        callback(bytes.is_ok() ? parse_tencent_book(bytes.value(), symbol) : Result<CnBookSnapshot>::err(bytes.error()));
    });
}

QNetworkReply* ChinaEquityFeed::request(const QUrl& url, const QByteArray& referer, BytesReply callback) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    request.setRawHeader("Referer", referer);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    auto* reply = network_.get(request);
    QTimer::singleShot(kRequestDeadlineMs, reply, [reply] {
        if (reply->isRunning()) {
            reply->setProperty("requestDeadline", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > kMaxBodyBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        reply->deleteLater();
        if (reply->property("requestDeadline").toBool())
            callback(Result<QByteArray>::err(
                QCoreApplication::translate("ChinaEquityFeed", "Market data request timed out.").toStdString()));
        else if (reply->error() != QNetworkReply::NoError)
            callback(Result<QByteArray>::err(reply->errorString().toStdString()));
        else
            callback(Result<QByteArray>::ok(reply->readAll()));
    });
    return reply;
}

} // namespace fincept::services::equity
