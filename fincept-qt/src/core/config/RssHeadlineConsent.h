#pragma once

#include "core/config/AppSettings.h"

#include <QCryptographicHash>
#include <QString>

namespace fincept::rss_consent {

// A user may reuse an ID or replace a built-in URL. Bind the local grant to
// both, without copying subscription credentials into settings or articles.
inline QString digest(const QString& value) {
    return QString::fromLatin1(QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex());
}

inline QString scope(const QString& id, const QString& url) {
    if (id.trimmed().isEmpty() || url.trimmed().isEmpty())
        return {};
    const QString key = digest(id);
    return key + QLatin1Char(':') + digest(key + url);
}

inline QString setting_key(const QString& id_hash) {
    return QStringLiteral("news/rssHeadlineConsent/") + id_hash;
}

// History runs on a worker thread. Never share a QSettings instance or
// inherit organisation-wide defaults for an explicit, device-local grant.
inline bool allowed(const QString& article_feed_id) {
    if (article_feed_id.size() != 129 || article_feed_id.at(64) != QLatin1Char(':'))
        return false;
    auto settings = app_settings::open();
    settings.setFallbacksEnabled(false);
    return settings.value(setting_key(article_feed_id.left(64))).toString() == article_feed_id &&
           settings.status() == QSettings::NoError;
}

// Also applies to updates and deletions arriving via cloud sync. Never
// import a grant from another device or restore it when an ID is reused.
inline bool discard_stale(const QString& id, const QString& current_url = {}) {
    auto settings = app_settings::open();
    settings.setFallbacksEnabled(false);
    const auto key = setting_key(digest(id));
    const auto grant = settings.value(key).toString();
    if (!grant.isEmpty() && grant != scope(id, current_url))
        settings.remove(key);
    // A preceding failed removal can still be in QSettings' in-memory
    // buffer. Always flush before accepting a change to the subscription.
    settings.sync();
    return settings.status() == QSettings::NoError;
}

inline bool set_allowed(const QString& id, const QString& url, bool enabled) {
    const auto grant = scope(id, url);
    if (grant.isEmpty())
        return false;
    auto settings = app_settings::open();
    settings.setFallbacksEnabled(false);
    const auto key = setting_key(digest(id));
    if (enabled)
        settings.setValue(key, grant);
    else
        settings.remove(key);
    settings.sync();
    if (settings.status() == QSettings::NoError)
        return true;
    // A failed write may still have left the new value in Qt's in-memory store.
    settings.remove(key);
    return false;
}

} // namespace fincept::rss_consent
