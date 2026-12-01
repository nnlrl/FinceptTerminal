#pragma once

#include <QByteArrayView>
#include <QUrl>

namespace fincept::no_auth::net {

inline constexpr auto kRejectMessage = "no-auth build: Fincept API disabled";

bool allows(QByteArrayView method, const QUrl& url, const QUrl& api_base = {});

} // namespace fincept::no_auth::net
