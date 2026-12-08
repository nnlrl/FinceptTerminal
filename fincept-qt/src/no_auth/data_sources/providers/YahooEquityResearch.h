#pragma once

#include "no_auth/placeholder/PlaceholderData.h"
#include "services/options/RatesMath.h"

#include <QDateTime>

namespace fincept::no_auth::data_sources {

/// Convert the Python connector response to the dataset envelope consumed by Equity Research.
QJsonDocument yahoo_equity_envelope(const QJsonDocument& response, const QString& dataset, const QString& request_key,
                                    const QDateTime& fetched_at, const services::options::rates::ZeroCurve& curve = {});

void fetch_yahoo_analyst(const QString& request_key, const QObject* context, placeholder::Reply reply);
void fetch_yahoo_options(const QString& request_key, const QObject* context, placeholder::Reply reply);
void fetch_yahoo_ownership(const QString& request_key, const QObject* context, placeholder::Reply reply);

} // namespace fincept::no_auth::data_sources
