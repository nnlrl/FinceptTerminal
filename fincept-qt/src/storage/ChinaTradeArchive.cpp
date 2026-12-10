#include "storage/ChinaTradeArchive.h"

#include "storage/sqlite/Database.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimeZone>
#include <QtEndian>

#include <cmath>

namespace fincept::storage {

namespace {

constexpr quint32 kMaxTradePayloadBytes = 32 * 1024 * 1024;
constexpr int kTradeFormatVersion = 1;
const QTimeZone kChinaTradeTimezone("Asia/Shanghai");

bool china_trade_matches(const trading::TradeData& trade, const QString& symbol, QDate date) {
    return trade.symbol == symbol && !trade.source.isEmpty() && std::isfinite(trade.price) && trade.price > 0 &&
           std::isfinite(trade.amount) && trade.amount > 0 && std::isfinite(trade.cost) &&
           QDateTime::fromMSecsSinceEpoch(trade.timestamp, kChinaTradeTimezone).date() == date;
}

} // namespace

Result<void> ChinaTradeArchive::save(const QString& symbol, QDate date, const Trades& trades) {
    if (symbol.isEmpty() || !date.isValid())
        return Result<void>::err("A symbol and session date are required");
    QJsonArray rows;
    for (const auto& trade : trades) {
        if (!china_trade_matches(trade, symbol, date))
            return Result<void>::err("Trade does not match the archive symbol, date, or required fields");
        rows.append(QJsonArray{trade.id, trade.side, trade.price, trade.amount, trade.cost,
                               static_cast<qint64>(trade.timestamp), trade.source});
    }
    const QByteArray payload = QJsonDocument(QJsonArray{kTradeFormatVersion, rows}).toJson(QJsonDocument::Compact);
    if (payload.size() > kMaxTradePayloadBytes)
        return Result<void>::err("Trade archive exceeds the session size limit");
    // Commit the entire ordered snapshot in one statement. A second process or
    // a restarted scheduler cannot replace the first verified session.
    const auto written = Database::instance().execute(
        QStringLiteral("INSERT INTO china_trade_archive (symbol, session_date, trades) VALUES (?, ?, ?) "
                       "ON CONFLICT (symbol, session_date) DO NOTHING"),
        {symbol, date.toString(Qt::ISODate), qCompress(payload)});
    if (written.is_err())
        return Result<void>::err(written.error());
    return Result<void>::ok();
}

Result<std::optional<ChinaTradeArchive::Trades>> ChinaTradeArchive::load(const QString& symbol, QDate date) {
    using Session = Result<std::optional<Trades>>;
    auto result = Database::instance().execute(
        QStringLiteral("SELECT trades FROM china_trade_archive WHERE symbol = ? AND session_date = ?"),
        {symbol, date.toString(Qt::ISODate)});
    if (result.is_err())
        return Session::err(result.error());
    auto& query = result.value();
    if (!query.next())
        return query.lastError().isValid() ? Session::err(query.lastError().text().toStdString())
                                           : Session::ok(std::nullopt);

    const QByteArray compressed = query.value(0).toByteArray();
    if (compressed.size() < 4 || qFromBigEndian<quint32>(compressed.constData()) > kMaxTradePayloadBytes)
        return Session::err("Invalid archived trade payload size");
    const auto snapshot = QJsonDocument::fromJson(qUncompress(compressed)).array();
    if (snapshot.size() != 2 || snapshot.at(0).toInt() != kTradeFormatVersion || !snapshot.at(1).isArray())
        return Session::err("Invalid archived trade snapshot");
    const QJsonArray rows = snapshot.at(1).toArray();
    Trades trades;
    trades.reserve(rows.size());
    for (const auto& row : rows) {
        const auto values = row.toArray();
        if (values.size() != 7)
            return Session::err("Invalid archived trade row");
        trading::TradeData trade{values.at(0).toString(), symbol, values.at(1).toString(), values.at(2).toDouble(),
                                 values.at(3).toDouble(), values.at(4).toDouble(), values.at(5).toInteger(),
                                 values.at(6).toString(), {}};
        if (!china_trade_matches(trade, symbol, date))
            return Session::err("Invalid archived trade fields");
        trades.push_back(std::move(trade));
    }
    return Session::ok(std::move(trades));
}

Result<QSet<QDate>> ChinaTradeArchive::dates(const QString& symbol, QDate first, QDate last) {
    using Dates = Result<QSet<QDate>>;
    auto result = Database::instance().execute(
        QStringLiteral("SELECT session_date FROM china_trade_archive "
                       "WHERE symbol = ? AND session_date BETWEEN ? AND ?"),
        {symbol, first.toString(Qt::ISODate), last.toString(Qt::ISODate)});
    if (result.is_err())
        return Dates::err(result.error());
    QSet<QDate> dates;
    auto& query = result.value();
    while (query.next())
        dates.insert(QDate::fromString(query.value(0).toString(), Qt::ISODate));
    if (query.lastError().isValid())
        return Dates::err(query.lastError().text().toStdString());
    return Dates::ok(std::move(dates));
}

Result<bool> ChinaTradeArchive::contains(const QString& symbol, QDate date) {
    auto result = Database::instance().execute(
        QStringLiteral("SELECT 1 FROM china_trade_archive WHERE symbol = ? AND session_date = ?"),
        {symbol, date.toString(Qt::ISODate)});
    if (result.is_err())
        return Result<bool>::err(result.error());
    auto& query = result.value();
    const bool found = query.next();
    if (query.lastError().isValid())
        return Result<bool>::err(query.lastError().text().toStdString());
    return Result<bool>::ok(found);
}

Result<void> ChinaTradeArchive::prune_before(QDate first_retained_date) {
    if (!first_retained_date.isValid())
        return Result<void>::err("A valid retention date is required");
    const auto deleted = Database::instance().execute(
        QStringLiteral("DELETE FROM china_trade_archive WHERE session_date < ?"),
        {first_retained_date.toString(Qt::ISODate)});
    if (deleted.is_err())
        return Result<void>::err(deleted.error());
    return Result<void>::ok();
}

} // namespace fincept::storage
