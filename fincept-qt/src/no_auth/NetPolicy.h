#pragma once

#include <QByteArrayView>
#include <QUrl>

class QNetworkReply;

namespace fincept::no_auth::net {

inline constexpr auto kRejectMessage = "no-auth build: Fincept API disabled";

bool allows(QByteArrayView method, const QUrl& url, const QUrl& api_base = {});

// Use with UserVerifiedRedirectPolicy to vet every resolved redirect before dispatch.
void guard_redirects(QNetworkReply* reply, const QUrl& api_base);
QByteArray redirect_rejection(const QNetworkReply* reply);

} // namespace fincept::no_auth::net
