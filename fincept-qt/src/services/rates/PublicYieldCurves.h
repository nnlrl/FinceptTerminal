#pragma once

#include "no_auth/placeholder/PlaceholderData.h"

#include <QDate>

namespace fincept::services::rates {

enum class Source { Treasury, Fred, Ecb, ChinaBond };

/// Dated observations in percent. The success envelope carries chronological
/// data.rows with ISO dates and tenor keys such as month_3, year_2 and year_10.
/// Missing tenor observations are omitted.
void fetch_yield_curve(Source source, QDate start, QDate end, const QObject* context, placeholder::Reply reply);

/// Adapt a source to the dataset registry's canonical URL and query.
placeholder::LiveFn yield_curve_provider(Source source);

} // namespace fincept::services::rates
