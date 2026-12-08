#pragma once

#include "no_auth/placeholder/PlaceholderData.h"

namespace fincept::services::macro {

placeholder::LiveFn public_macro_provider(const QString& provider);

/// Dispatch through the selected provider for each requested market. Views
/// covering several markets preserve each market's result or failure.
void fetch_public_macro(const QString& dataset, const QString& request_key, const QObject* context,
                        placeholder::Reply reply);

} // namespace fincept::services::macro
