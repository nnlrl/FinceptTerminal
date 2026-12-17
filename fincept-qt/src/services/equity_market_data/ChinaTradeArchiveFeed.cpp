#include "services/equity_market_data/ChinaTradeArchiveFeed.h"

#include "services/equity_market_data/ChinaEquityFeed.h"

#include <QDeadlineTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSet>
#include <QTcpSocket>
#include <QThread>
#include <QTimeZone>
#include <QTimer>
#include <QUrlQuery>
#include <QtEndian>

#include <algorithm>
#include <bit>
#include <cmath>
#include <optional>

#if defined(_WIN32) && !defined(Z_PREFIX)
#    define Z_PREFIX
#endif
#include <zlib.h>

namespace fincept::services::equity {

namespace {

using SessionResult = Result<VerifiedChinaTradeSession>;
using BytesResult = Result<QByteArray>;

constexpr int kHeaderBytes = 16;
constexpr int kPageSize = 1200;
constexpr int kMaxPages = 24;
constexpr int kMaxFrameBody = 32 * 1024;
constexpr int kFirstTradeMinute = 9 * 60 + 25;
constexpr int kMorningCloseMinute = 11 * 60 + 30;
constexpr int kAfternoonOpenMinute = 13 * 60;
constexpr int kCloseMinute = 15 * 60;
constexpr int kAfterHoursStartMinute = 15 * 60 + 5;
constexpr int kAfterHoursEndMinute = 15 * 60 + 30;
constexpr int kDeadlineMs = 12000;
constexpr int kSocketIdleTimeoutMs = 2500;
constexpr int kSocketWaitSliceMs = 100;
constexpr int kHistoryPageIntervalMs = 100;
constexpr int kDailyBodyLimit = 16 * 1024;
const QTimeZone kShanghai("Asia/Shanghai");

struct Page {
    QByteArray previous_close;
    struct Row {
        quint16 minute;
        qint64 price_cents;
        qint64 lots;
        qint64 side;
    };
    QVector<Row> rows;
};

struct DailyBar {
    qint64 previous_close;
    qint64 low;
    qint64 high;
    qint64 close;
    qint64 regular_shares;
    qint64 after_hours_shares;
    qint64 after_hours_yuan;
};

qint64 price_cents(double price) {
    if (!std::isfinite(price) || price <= 0 || price > 1000000)
        return 0;
    return qRound64(price * 100);
}

QString tencent_ticker(const QString& symbol) {
    return (symbol.endsWith(".SS") ? "sh" : "sz") + symbol.left(6);
}

// The provider quotes decimal text. Parse scaled nonnegative integers without
// accepting rounding, exponents or partial numbers.
std::optional<qint64> fixed_units(QStringView text, int decimals) {
    if (text.isEmpty() || text.size() > 18 || text.front() < '0' || text.front() > '9' || text.back() == '.')
        return std::nullopt;
    qint64 units = 0;
    bool fraction = false;
    for (const auto c : text) {
        if (c == '.' && !fraction) {
            fraction = true;
            continue;
        }
        if (c < '0' || c > '9')
            return std::nullopt;
        if (fraction && decimals == 0) {
            if (c != '0')
                return std::nullopt;
            continue;
        }
        if (fraction)
            --decimals;
        units = units * 10 + c.unicode() - '0';
    }
    // Restrict the scaled amount to a range safely inside signed 64-bit.
    while (decimals-- > 0) {
        if (units > 100000000000000000)
            return std::nullopt;
        units *= 10;
    }
    return units;
}

std::optional<DailyBar> parse_daily_bar(const QByteArray& bytes, const QString& symbol, QDate date) {
    if (bytes.size() > kDailyBodyLimit)
        return std::nullopt;
    const auto response = QJsonDocument::fromJson(bytes).object();
    const auto ticker = tencent_ticker(symbol);
    const auto data = response.value("data").toObject().value(ticker).toObject();
    if (response.value("code").toInt(-1) != 0)
        return std::nullopt;
    const auto bars = data.value("day").toArray(); // "day" is the unadjusted series.
    const auto day = date.toString(Qt::ISODate);
    QJsonArray bar;
    for (const auto& candidate : bars) {
        const auto fields = candidate.toArray();
        if (fields.isEmpty() || fields.first().toString() != day)
            continue;
        if (!bar.isEmpty())
            return std::nullopt;
        bar = fields;
    }
    if (bar.size() < 6)
        return std::nullopt;
    const auto open = price_cents(bar.at(1).toString().toDouble());
    const auto close = price_cents(bar.at(2).toString().toDouble());
    const auto high = price_cents(bar.at(3).toString().toDouble());
    const auto low = price_cents(bar.at(4).toString().toDouble());
    // For STAR Market sources use shares, while the other Shanghai and
    // Shenzhen A-share series report lots of 100. TDX always reports lots.
    const bool star = symbol.endsWith(".SS") && (symbol.startsWith("688") || symbol.startsWith("689"));
    const int shares_per_bar_unit = star ? 1 : 100;
    const auto regular_units = fixed_units(bar.at(5).toString(), 0);
    if (!regular_units || *regular_units <= 0 || *regular_units > 1000000000000 ||
        low <= 0 || open < low || open > high || close < low || close > high)
        return std::nullopt;

    // The same payload carries a quote for today's split of regular and fixed-price
    // trading. Require its own date and post-close time, independently of the bar.
    const auto quote = data.value("qt").toObject().value(ticker).toArray();
    if (quote.size() <= 59 || quote.at(2).toString() != symbol.left(6))
        return std::nullopt;
    const auto timestamp = quote.at(30).toString();
    const auto quote_time = QTime::fromString(timestamp.mid(8), "HHmmss");
    if (timestamp.size() != 14 || timestamp.left(8) != date.toString("yyyyMMdd") ||
        !quote_time.isValid() || quote_time < QTime(15, 31))
        return std::nullopt;
    const auto previous_close = price_cents(quote.at(4).toString().toDouble());
    const auto quoted_units = fixed_units(quote.at(6).toString(), 0);
    // The quote expresses fixed-price turnover in units of ten thousand yuan.
    const auto after_hours_yuan = fixed_units(quote.at(58).toString(), 4);
    const auto after_hours_units = fixed_units(quote.at(59).toString(), 0);
    if (previous_close <= 0 || !quoted_units || *quoted_units != *regular_units ||
        !after_hours_yuan || !after_hours_units || *after_hours_units > 1000000000000)
        return std::nullopt;
    return DailyBar{previous_close, low, high, close, *regular_units * shares_per_bar_unit,
                    *after_hours_units * shares_per_bar_unit, *after_hours_yuan};
}

std::optional<qint64> read_number(QByteArrayView bytes, qsizetype& pos) {
    if (pos >= bytes.size())
        return std::nullopt;
    auto byte = static_cast<quint8>(bytes.at(pos++));
    const bool negative = byte & 0x40;
    qint64 value = byte & 0x3f;
    for (int shift = 6; byte & 0x80; shift += 7) {
        if (pos >= bytes.size() || shift > 27)
            return std::nullopt;
        byte = static_cast<quint8>(bytes.at(pos++));
        value |= static_cast<qint64>(byte & 0x7f) << shift;
    }
    return negative ? -value : value;
}

BytesResult unpack_frame(const QByteArray& frame, quint16 expected_command) {
    if (frame.size() < kHeaderBytes || !frame.startsWith(QByteArrayView("\xb1\xcb\x74\0", 4)) ||
        qFromLittleEndian<quint16>(frame.constData() + 10) != expected_command)
        return BytesResult::err("Invalid TongDaXin response header");
    const auto packed_size = qFromLittleEndian<quint16>(frame.constData() + 12);
    const auto unpacked_size = qFromLittleEndian<quint16>(frame.constData() + 14);
    if (packed_size == 0 || packed_size > kMaxFrameBody || unpacked_size == 0 ||
        unpacked_size > kMaxFrameBody || frame.size() != kHeaderBytes + packed_size)
        return BytesResult::err("Invalid TongDaXin response size");
    const auto* packed = frame.constData() + kHeaderBytes;
    if (packed_size == unpacked_size)
        return BytesResult::ok(frame.mid(kHeaderBytes));
    QByteArray unpacked(unpacked_size, Qt::Uninitialized);
    z_stream stream{};
    if (inflateInit(&stream) != Z_OK)
        return BytesResult::err("TongDaXin decompressor unavailable");
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed));
    stream.avail_in = packed_size;
    stream.next_out = reinterpret_cast<Bytef*>(unpacked.data());
    stream.avail_out = unpacked_size;
    const auto status = inflate(&stream, Z_FINISH);
    const bool complete = status == Z_STREAM_END && stream.total_out == unpacked_size && stream.avail_in == 0;
    inflateEnd(&stream);
    return complete ? BytesResult::ok(std::move(unpacked)) : BytesResult::err("Invalid TongDaXin compressed frame");
}

std::optional<Page> parse_page(const QByteArray& frame) {
    const auto decoded = unpack_frame(frame, 0x0fb5);
    if (decoded.is_err() || decoded.value().size() < 6)
        return std::nullopt;
    const auto& bytes = decoded.value();
    const auto count = qFromLittleEndian<quint16>(bytes.constData());
    if (count > kPageSize)
        return std::nullopt;
    Page page{bytes.mid(2, 4), {}};
    page.rows.reserve(count);
    qsizetype pos = 6;
    qint64 price = 0;
    quint16 previous_minute = 0;
    for (int i = 0; i < count; ++i) {
        if (bytes.size() - pos < 2)
            return std::nullopt;
        const auto minute = qFromLittleEndian<quint16>(bytes.constData() + pos);
        pos += 2;
        const auto delta = read_number(bytes, pos);
        const auto lots = read_number(bytes, pos);
        const auto side = read_number(bytes, pos);
        const auto extra = read_number(bytes, pos);
        if (!delta || !lots || !side || !extra || *lots < 0 || *side < 0 ||
            minute < previous_minute || minute >= 24 * 60)
            return std::nullopt;
        price += *delta;
        if (price <= 0 || price > 100000000)
            return std::nullopt;
        previous_minute = minute;
        page.rows.push_back({minute, price, *lots, *side});
    }
    if (pos != bytes.size())
        return std::nullopt;
    return page;
}

QByteArray dated_request(const QString& symbol, QDate date, quint16 offset) {
    QByteArray request = QByteArray::fromHex("0c013001000112001200b50f");
    request.resize(28);
    qToLittleEndian(static_cast<quint32>(date.year() * 10000 + date.month() * 100 + date.day()), request.data() + 12);
    qToLittleEndian<quint16>(symbol.endsWith(".SS") ? 1 : 0, request.data() + 16);
    const auto code = symbol.left(6).toLatin1();
    std::copy_n(code.constData(), 6, request.data() + 18);
    qToLittleEndian(offset, request.data() + 24);
    qToLittleEndian<quint16>(kPageSize, request.data() + 26);
    return request;
}

SessionResult assemble(const QString& symbol, QDate date, const DailyBar& bar, const QVector<Page>& pages) {
    const auto midnight = QDateTime(date, QTime(0, 0), kShanghai).toMSecsSinceEpoch();
    QVector<trading::TradeData> trades;
    qint64 regular_shares = 0;
    qint64 after_hours_shares = 0;
    qint64 after_hours_yuan = 0;
    qint64 close = 0;
    for (auto page = pages.crbegin(); page != pages.crend(); ++page) {
        for (const auto& row : page->rows) {
            if (row.lots == 0)
                continue;
            const auto shares = row.lots * 100;
            const auto yuan = row.lots * row.price_cents;
            if (row.side == 5) {
                if (row.minute < kAfterHoursStartMinute || row.minute > kAfterHoursEndMinute ||
                    row.price_cents != bar.close || shares > bar.after_hours_shares - after_hours_shares ||
                    yuan > bar.after_hours_yuan - after_hours_yuan)
                    return SessionResult::err("TongDaXin fixed-price prints do not match the dated Tencent quote");
                after_hours_shares += shares;
                after_hours_yuan += yuan;
            } else {
                const bool outside_session = row.minute < kFirstTradeMinute || row.minute > kCloseMinute ||
                    (row.minute > kMorningCloseMinute && row.minute < kAfternoonOpenMinute);
                if (outside_session || row.price_cents < bar.low || row.price_cents > bar.high ||
                    shares > bar.regular_shares - regular_shares)
                    return SessionResult::err("TongDaXin tape is inconsistent with the dated regular-session bar");
                regular_shares += shares;
                close = row.price_cents;
            }
            const auto side = row.side == 0 ? QStringLiteral("buy") : row.side == 1 ? QStringLiteral("sell") : QString{};
            trades.append({QString::number(trades.size()), symbol, side, static_cast<double>(row.price_cents) / 100,
                           static_cast<double>(row.lots), static_cast<double>(yuan), midnight + row.minute * 60000,
                           QStringLiteral("TongDaXin"), {}});
        }
    }
    // Split prints aggregate multiple trades. Their observed range may be
    // strictly inside the day bar's exchange high/low.
    if (regular_shares != bar.regular_shares || close != bar.close)
        return SessionResult::err("TongDaXin volume or close does not match the dated regular-session bar");
    if (after_hours_shares != bar.after_hours_shares || after_hours_yuan != bar.after_hours_yuan)
        return SessionResult::err("TongDaXin fixed-price totals do not match the dated Tencent quote");
    return SessionResult::ok({date, std::move(trades)});
}

bool archive_stopping() {
    return QThread::currentThread()->isInterruptionRequested();
}

bool wait_for_connection(QTcpSocket& socket, const QDeadlineTimer& deadline) {
    if (!archive_stopping() && !deadline.hasExpired() && socket.state() == QAbstractSocket::ConnectingState) {
        // A timed out waitForConnected() aborts the connection, so short
        // blocking waits cannot be used during connect.
        QEventLoop loop;
        QTimer poll;
        QObject::connect(&socket, &QTcpSocket::stateChanged, &loop, &QEventLoop::quit);
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (archive_stopping())
                loop.quit();
        });
        QTimer::singleShot(static_cast<int>(deadline.remainingTime()), Qt::PreciseTimer, &loop, &QEventLoop::quit);
        poll.start(kSocketWaitSliceMs);
        loop.exec();
    }
    return !archive_stopping() && !deadline.hasExpired() && socket.state() == QAbstractSocket::ConnectedState;
}

template <typename Wait>
bool wait_for_socket_progress(QTcpSocket& socket, const QDeadlineTimer& deadline, Wait wait) {
    const QDeadlineTimer idle(kSocketIdleTimeoutMs);
    while (!archive_stopping() && !deadline.hasExpired() && !idle.hasExpired() &&
           socket.state() == QAbstractSocket::ConnectedState) {
        const auto slice = qMin<qint64>(kSocketWaitSliceMs, qMin(deadline.remainingTime(), idle.remainingTime()));
        if ((socket.*wait)(static_cast<int>(slice)))
            return !archive_stopping();
        if (socket.error() != QAbstractSocket::SocketTimeoutError)
            return false;
    }
    return false;
}

bool read_exact(QTcpSocket& socket, QByteArray& out, qsizetype length, const QDeadlineTimer& deadline) {
    while (out.size() < length && !archive_stopping() && !deadline.hasExpired()) {
        if (socket.bytesAvailable() == 0 && !wait_for_socket_progress(socket, deadline, &QTcpSocket::waitForReadyRead))
            return false;
        out += socket.read(length - out.size());
    }
    return !archive_stopping() && out.size() == length;
}

BytesResult send_and_receive(QTcpSocket& socket, const QByteArray& request, const QDeadlineTimer& deadline) {
    if (archive_stopping() || deadline.hasExpired() || socket.write(request) != request.size())
        return BytesResult::err("TongDaXin request could not be written");
    while (socket.bytesToWrite() > 0) {
        if (!wait_for_socket_progress(socket, deadline, &QTcpSocket::waitForBytesWritten))
            return BytesResult::err("TongDaXin request write timed out");
    }

    QByteArray frame;
    if (!read_exact(socket, frame, kHeaderBytes, deadline))
        return BytesResult::err("TongDaXin response header timed out or was truncated");
    if (QByteArrayView(frame).sliced(5, 3) != QByteArrayView(request).sliced(1, 3))
        return BytesResult::err("TongDaXin response did not match the request");
    const auto packed_size = qFromLittleEndian<quint16>(frame.constData() + 12);
    if (packed_size == 0 || packed_size > kMaxFrameBody)
        return BytesResult::err("TongDaXin response exceeded frame limits");
    if (!read_exact(socket, frame, kHeaderBytes + packed_size, deadline))
        return BytesResult::err("TongDaXin response body timed out or was truncated");
    return BytesResult::ok(std::move(frame));
}

SessionResult verify_tdx_history(const QString& symbol, QDate date, const DailyBar& bar,
                                 const ChinaArchiveExchange& exchange) {
    QVector<Page> pages;
    QSet<QByteArray> received;
    quint16 offset = 0;
    for (int i = 0; i < kMaxPages; ++i) {
        const auto bytes = exchange(dated_request(symbol, date, offset));
        if (bytes.is_err())
            return SessionResult::err(bytes.error());
        if (received.contains(bytes.value()))
            return SessionResult::err("Repeated TongDaXin history page");
        received.insert(bytes.value());
        auto page = parse_page(bytes.value());
        if (!page)
            return SessionResult::err("Invalid TongDaXin history page");
        const auto previous_close = std::bit_cast<float>(qFromLittleEndian<quint32>(page->previous_close.constData()));
        if (price_cents(previous_close) != bar.previous_close ||
            (!pages.isEmpty() && page->previous_close != pages.front().previous_close))
            return SessionResult::err("TongDaXin previous close does not match the dated bar or earlier pages");
        if (page->rows.isEmpty())
            return assemble(symbol, date, bar, pages);
        if (!pages.isEmpty() && page->rows.back().minute > pages.back().rows.front().minute)
            return SessionResult::err("TongDaXin history pages do not follow chronological order");

        offset += static_cast<quint16>(page->rows.size());
        pages.append(std::move(*page));
    }
    return SessionResult::err("Missing TongDaXin terminal page within the archive page limit");
}

SessionResult fetch_tdx(const QString& symbol, QDate date, const DailyBar& bar) {
    QTcpSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.setReadBufferSize(kHeaderBytes + kMaxFrameBody);
    const QDeadlineTimer deadline(kDeadlineMs);
    const QDeadlineTimer connect_deadline(kSocketIdleTimeoutMs);
    socket.connectToHost(QHostAddress(QStringLiteral("180.153.18.170")), 7709);
    if (!wait_for_connection(socket, connect_deadline))
        return SessionResult::err("TongDaXin quote server could not be reached");

    // Standard anonymous quote-server setup, then one dated command at a time.
    static const QByteArray setup[] = {
        QByteArray::fromHex("0c0218930001030003000d0001"),
        QByteArray::fromHex("0c0218940001030003000d0002"),
        QByteArray::fromHex("0c031899000120002000db0fd5d0c9ccd6a4a8af0000008fc22540130000d500c9ccbdf0d7ea00000002")};
    for (const auto& request : setup) {
        const auto frame = send_and_receive(socket, request, deadline);
        if (frame.is_err() || unpack_frame(frame.value(), qFromLittleEndian<quint16>(request.constData() + 10)).is_err())
            return SessionResult::err("TongDaXin quote-server setup failed");
    }

    return verify_tdx_history(symbol, date, bar, [&](const QByteArray& request) {
        // All calls run on the dedicated archive thread.
        if (!archive_stopping() && !deadline.hasExpired()) {
            const auto pause_ms = qMin<qint64>(kHistoryPageIntervalMs, deadline.remainingTime());
            QThread::msleep(static_cast<unsigned long>(pause_ms));
        }
        return send_and_receive(socket, request, deadline);
    });
}

} // namespace

Result<VerifiedChinaTradeSession> verify_china_trade_session(const QString& symbol, QDate date,
                                                            const QByteArray& daily_bar,
                                                            const ChinaArchiveExchange& exchange) {
    if (!date.isValid() || symbol.isEmpty() || china_equity_symbol(symbol) != symbol)
        return SessionResult::err("An A-share symbol and trading date are required");
    const auto bar = parse_daily_bar(daily_bar, symbol, date);
    if (!bar)
        return SessionResult::err("Dated Tencent daily bar or final fixed-price quote unavailable");

    return verify_tdx_history(symbol, date, *bar, exchange);
}

void ChinaTradeArchiveFeed::request(const QString& symbol, QDate date, ChinaArchiveCompletion completion) {
    if (!date.isValid() || symbol.isEmpty() || china_equity_symbol(symbol) != symbol) {
        completion(SessionResult::err("An A-share symbol and trading date are required"));
        return;
    }

    QUrl url(QStringLiteral("https://web.ifzq.gtimg.cn/appstock/app/fqkline/get"));
    const auto param = QStringLiteral("%1,day,%2,%3,5,")
                           .arg(tencent_ticker(symbol), date.toString(Qt::ISODate), date.addDays(1).toString(Qt::ISODate));
    url.setQuery(QUrlQuery({{QStringLiteral("param"), param}}));
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    auto* reply = network_.get(request);
    reply->setReadBufferSize(kDailyBodyLimit + 1);
    QTimer::singleShot(5000, reply, [reply] {
        if (reply->isRunning())
            reply->abort();
    });
    connect(reply, &QIODevice::readyRead, reply, [reply] {
        if (reply->bytesAvailable() > kDailyBodyLimit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [reply, symbol, date, completion = std::move(completion)] {
        reply->deleteLater();
        if (archive_stopping())
            return;
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > kDailyBodyLimit) {
            completion(SessionResult::err("Tencent daily bar request failed"));
            return;
        }
        const auto bar = parse_daily_bar(reply->readAll(), symbol, date);
        if (!bar) {
            completion(SessionResult::err("Dated Tencent daily bar or final fixed-price quote unavailable"));
            return;
        }
        auto result = fetch_tdx(symbol, date, *bar);
        if (!archive_stopping())
            completion(std::move(result));
    });
}

} // namespace fincept::services::equity
