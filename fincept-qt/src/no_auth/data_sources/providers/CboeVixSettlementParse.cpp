#include "no_auth/data_sources/providers/CboeVixSettlement.h"
#include "trading/instruments/parsers/CsvUtil.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace fincept::no_auth::data_sources {

Result<QJsonObject> parse_cboe_vix_settlement(const QByteArray& csv, QDate settlement_date) {
    using namespace trading::csv;
    if (!settlement_date.isValid())
        return Result<QJsonObject>::err(
            QCoreApplication::translate("DataSources", "Invalid Cboe settlement date.").toStdString());
    const QString text = QString::fromUtf8(csv);
    const auto lines = QStringView(text).split(u'\n', Qt::SkipEmptyParts);
    const auto columns = lines.isEmpty() ? QHash<QString, int>{} : header_index(lines.first().trimmed());
    for (const auto* column : {"PRODUCT", "SYMBOL", "EXPIRATION DATE", "PRICE"}) {
        if (!columns.contains(QLatin1String(column)))
            return Result<QJsonObject>::err(
                QCoreApplication::translate("DataSources", "Invalid Cboe settlement CSV columns.").toStdString());
    }

    struct Contract {
        QString symbol;
        QDate expiry;
        double price;
        bool weekly;
    };
    QList<Contract> active;
    static const QRegularExpression vx_symbol(QStringLiteral(R"(^VX([0-9]{2})?/.+$)"));
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const auto row = split_csv_line(lines.at(i).trimmed());
        if (field(row, columns, QStringLiteral("PRODUCT")) != QLatin1String("VX"))
            continue;
        const auto expiry = QDate::fromString(field(row, columns, QStringLiteral("EXPIRATION DATE")), Qt::ISODate);
        if (expiry.isValid() && expiry < settlement_date)
            continue;
        const auto symbol = field(row, columns, QStringLiteral("SYMBOL"));
        const auto match = vx_symbol.match(symbol);
        bool valid_price = false;
        const double price = field(row, columns, QStringLiteral("PRICE")).toDouble(&valid_price);
        if (!expiry.isValid() || !match.hasMatch() || !valid_price || !std::isfinite(price) || price <= 0)
            return Result<QJsonObject>::err(
                QCoreApplication::translate("DataSources", "Invalid VX contract in the Cboe settlement CSV.")
                    .toStdString());
        active.append({symbol, expiry, price, match.capturedLength(1) > 0});
    }
    if (active.isEmpty())
        return Result<QJsonObject>::ok({});

    std::ranges::sort(active, {}, &Contract::expiry);
    QJsonArray contracts;
    QList<double> monthly_prices;
    for (const auto& c : active) {
        contracts.append(QJsonObject{{"symbol", c.symbol},
                                     {"expiration_date", c.expiry.toString(Qt::ISODate)},
                                     {"days_to_expiration", settlement_date.daysTo(c.expiry)},
                                     {"settlement", c.price},
                                     {"weekly", c.weekly}});
        if (!c.weekly && monthly_prices.size() < 2)
            monthly_prices.append(c.price);
    }

    QString structure = QStringLiteral("unknown");
    QJsonValue spread;
    if (monthly_prices.size() == 2) {
        const double front = monthly_prices.first();
        const double second = monthly_prices.last();
        spread = (second - front) / front * 100.0;
        structure = front < second ? QStringLiteral("contango")
                    : front > second ? QStringLiteral("backwardation")
                                     : QStringLiteral("flat");
    }
    return Result<QJsonObject>::ok({{"settlement_date", settlement_date.toString(Qt::ISODate)},
                                    {"contracts", contracts},
                                    {"structure", structure},
                                    {"front_to_second_month_pct", spread}});
}

} // namespace fincept::no_auth::data_sources
