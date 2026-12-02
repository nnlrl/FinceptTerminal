#pragma once

#include "core/result/Result.h"
#include "no_auth/placeholder/PlaceholderData.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace fincept::no_auth::geo {

inline void answer(const QString& dataset, const QString& request_key, const QObject* context,
                   std::function<void(Result<QJsonDocument>)> reply) {
    placeholder::answer(dataset, request_key, context, [reply = std::move(reply)](const QJsonDocument& doc) {
        const auto root = doc.object();
        if (root.value(QStringLiteral("success")).toBool())
            reply(Result<QJsonDocument>::ok(doc));
        else
            reply(Result<QJsonDocument>::err(root.value(QStringLiteral("message")).toString().toStdString()));
    });
}

} // namespace fincept::no_auth::geo
