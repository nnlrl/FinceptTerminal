#pragma once

#include "core/result/Result.h"
#include "no_auth/placeholder/PlaceholderData.h"

#include <QByteArray>
#include <QDate>
#include <QJsonObject>

namespace fincept::no_auth::data_sources {

/// Parse a Cboe daily settlement CSV. A valid response with no active VX
/// rows yields an empty object so callers can look for a prior settlement.
Result<QJsonObject> parse_cboe_vix_settlement(const QByteArray& csv, QDate settlement_date);

void fetch_cboe_vix_settlement(const QString& request_key, const QObject* context, placeholder::Reply reply);

} // namespace fincept::no_auth::data_sources
