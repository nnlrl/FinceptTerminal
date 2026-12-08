#pragma once

#include "core/result/Result.h"
#include "no_auth/placeholder/PlaceholderData.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

namespace fincept::no_auth::data_sources {

struct EconomicCalendarFeed {
    QDate first;
    QDate last;
    QJsonArray events;
};

Result<EconomicCalendarFeed> parse_forex_factory_calendar(const QJsonDocument& response);
Result<EconomicCalendarFeed> parse_nasdaq_economic_calendar(const QJsonDocument& response, QDate day);
Result<EconomicCalendarFeed> parse_china_economic_calendar(const QJsonDocument& response, QDate start, QDate end);

QJsonDocument economic_calendar_envelope(const QList<EconomicCalendarFeed>& feeds, const QString& request_key,
                                         QDate start, QDate end);

void fetch_forex_factory_calendar(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_nasdaq_economic_calendar(const QString& key, const QObject* context, placeholder::Reply reply);
void fetch_china_economic_calendar(const QString& key, const QObject* context, placeholder::Reply reply);

} // namespace fincept::no_auth::data_sources
