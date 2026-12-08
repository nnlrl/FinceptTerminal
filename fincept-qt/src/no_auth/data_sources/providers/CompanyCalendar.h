#pragma once

#include "core/result/Result.h"
#include "no_auth/placeholder/PlaceholderData.h"
#include "services/fincept_data/FinceptDataModels.h"

#include <QJsonArray>

namespace fincept::no_auth::data_sources {

Result<QJsonArray> parse_nasdaq_earnings(const QJsonDocument& document);
Result<QJsonArray> parse_finnhub_earnings(const QJsonDocument& document);
Result<QJsonArray> parse_china_earnings(const QJsonDocument& document);
Result<QJsonArray> parse_nasdaq_ipos(const QJsonDocument& document);
Result<QJsonArray> parse_nasdaq_splits(const QJsonDocument& document);
QJsonDocument company_calendar_envelope(services::fincept_data::CalendarKind kind, const QJsonArray& rows,
                                        const QString& key, QDate start, QDate end);

void fetch_nasdaq_earnings(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_finnhub_earnings(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_china_earnings(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_nasdaq_ipos(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_nasdaq_splits(const QString& key, const QObject* context, placeholder::Reply reply);

} // namespace fincept::no_auth::data_sources
