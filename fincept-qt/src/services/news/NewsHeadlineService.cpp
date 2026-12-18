#include "services/news/NewsHeadlineService.h"

#include "core/config/RssHeadlineConsent.h"
#include "services/news/NewsLanguage.h"
#include "services/news/NewsService.h"
#include "storage/cache/CacheManager.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>

namespace fincept::services {

QStringList NewsHeadline::lines(bool with_original) const {
    QStringList result;
    if (!english.isEmpty())
        result << english;
    if (!simplified.isEmpty())
        result << simplified;
    if ((with_original || result.size() < 2) && !result.contains(original))
        result << original;
    return result;
}

NewsHeadlineService::NewsHeadlineService(Translate translate, int timeout_ms)
    : translate_(std::move(translate)), timeout_ms_(timeout_ms) {
    pause_.setSingleShot(true);
    pause_.setTimerType(Qt::PreciseTimer);
    connect(&pause_, &QTimer::timeout, this, &NewsHeadlineService::dispatch);
}

void NewsHeadlineService::pause_requests(int delay_ms) {
    if (delay_ms > pause_.remainingTime())
        pause_.start(delay_ms);
}

QString RSSFeed::article_feed_id() const {
    return public_feed ? id : rss_consent::scope(id, url);
}

bool NewsHeadlineService::auto_translate(const RSSFeed& feed) {
    return feed.public_feed || rss_consent::allowed(feed.article_feed_id());
}

bool NewsHeadlineService::set_auto_translate(const RSSFeed& feed, bool enabled) {
    if (feed.public_feed)
        return false;
    const bool saved = rss_consent::set_allowed(feed.id, feed.url, enabled);
    const auto id = feed.article_feed_id();
    if (!enabled || !saved) {
        // Discard old work even if the user opts back in before a reply or
        // retry arrives. A request already handed to the network cannot be unsent.
        const auto revoked = [&id](const Job& job) { return !job.first.public_feed && job.first.feed_id == id; };
        pending_.removeIf(revoked);
        for (auto* timers : {&active_, &cooling_}) {
            for (const auto& job : timers->keys()) {
                if (!revoked(job))
                    continue;
                auto* timer = timers->take(job);
                timer->stop();
                timer->deleteLater();
            }
        }
        for (const auto& job : failures_.keys())
            if (revoked(job))
                failures_.remove(job);
        dispatch();
    }
    emit consent_changed(id);
    return saved;
}

bool NewsHeadlineService::Key::allowed() const {
    return !feed_id.isEmpty() && !original.trimmed().isEmpty() && (public_feed || rss_consent::allowed(feed_id));
}

QString NewsHeadlineService::Key::cache_key() const {
    const auto bytes = QJsonDocument(QJsonArray{feed_id, public_feed, original}).toJson(QJsonDocument::Compact);
    return QStringLiteral("news:headline:v1:") +
           QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

NewsHeadline NewsHeadlineService::cached(const NewsArticle& article) {
    const Key key{article.feed_id, article.public_feed, article.headline};
    if (key.allowed()) {
        if (const auto data = CacheManager::instance().try_get(key.cache_key())) {
            // History reads can overlap revocation while waiting for the database.
            if (!key.allowed())
                return {article.headline, {}, {}};
            const auto obj = QJsonDocument::fromJson(data->toUtf8()).object();
            return {article.headline, obj["en"].toString(), obj["zh-CN"].toString()};
        }
    }
    return {article.headline, {}, {}};
}

std::function<bool(const NewsArticle&)> NewsHeadlineService::cached_matcher(const QString& text) {
    // Avoid a cache DB round trip per article across a month of history.
    // The JSON text only narrows candidate keys. Always re-check the actual
    // fields through cached() with the current title and consent.
    const auto json = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    const auto literal = QString::fromUtf8(json.sliced(2, json.size() - 4)); // strip [" and "]
    auto keys = CacheManager::instance().keys_containing(QStringLiteral("news_headlines"), literal);
    return [text, keys = std::move(keys)](const NewsArticle& article) {
        if (keys.isEmpty() || article.feed_id.isEmpty())
            return false;
        const Key key{article.feed_id, article.public_feed, article.headline};
        if (!keys.contains(key.cache_key()))
            return false;
        const auto pair = cached(article);
        return pair.english.contains(text, Qt::CaseInsensitive) || pair.simplified.contains(text, Qt::CaseInsensitive);
    };
}

NewsHeadline NewsHeadlineService::lookup(const NewsArticle& article) const {
    const Key key{article.feed_id, article.public_feed, article.headline};
    if (!key.allowed())
        return {article.headline, {}, {}};
    const auto* entry = entries_.object(key);
    return entry ? *entry : cached(article);
}

NewsHeadline NewsHeadlineService::request(const NewsArticle& article, Priority priority) {
    const Key key{article.feed_id, article.public_feed, article.headline};
    if (!key.allowed())
        return {key.original, {}, {}};

    auto* entry = entries_.object(key);
    if (!entry) {
        entry = new NewsHeadline(cached(article));
        // Only guess on a cold miss. A cached partial response can already have
        // corrected an inaccurate local language guess.
        if (entry->english.isEmpty() && entry->simplified.isEmpty()) {
            const QString lang = news_lang::detect(article.headline, article.lang).code;
            if (lang == QLatin1String("en"))
                entry->english = article.headline;
            if (lang == QLatin1String("zh"))
                entry->simplified = article.headline;
        }
        entries_.insert(key, entry);
    }

    if (entry->english.isEmpty())
        enqueue({key, QStringLiteral("en")}, priority);
    if (entry->simplified.isEmpty())
        enqueue({key, QStringLiteral("zh-CN")}, priority);
    dispatch();
    return lookup(article);
}

void NewsHeadlineService::enqueue(const Job& job, Priority priority) {
    if (active_.contains(job) || cooling_.contains(job))
        return;
    // Scrolling and opening a detail move that title ahead of old viewport work.
    if (priority == Priority::Visible) {
        pending_.removeOne(job);
        pending_.prepend(job);
    } else if (!pending_.contains(job)) {
        pending_.append(job);
    }
    if (pending_.size() > 128)
        failures_.remove(pending_.takeLast());
}

void NewsHeadlineService::dispatch() {
    while (!pause_.isActive() && active_.size() < 3 && !pending_.isEmpty()) {
        const auto job = pending_.takeFirst();
        if (!job.first.allowed() || !entries_.contains(job.first)) {
            failures_.remove(job);
            continue;
        }

        // HttpClient has an inactivity timeout. Bound total time as well, and
        // identify each attempt so a late reply cannot finish its successor.
        auto* deadline = new QTimer(this);
        deadline->setSingleShot(true);
        active_.insert(job, deadline);
        const auto reply = [self = QPointer(this), job, timer = QPointer(deadline)](
                               bool ok, QString translated, const QString& detected) {
            if (!self || !timer || self->active_.value(job) != timer)
                return;
            self->active_.remove(job);
            timer->stop();
            timer->deleteLater();
            self->finish(job, ok, std::move(translated), detected);
            if (self)
                self->dispatch();
        };
        connect(deadline, &QTimer::timeout, this, [reply] { reply(false, {}, {}); });
        deadline->start(timeout_ms_);
        translate_(job.first.original, job.second, reply);
    }
}

void NewsHeadlineService::retry_later(const Job& job) {
    // Two automatic retries. After that only a fresh view request may restart
    // the cycle, and a repaint during the cooldown cannot bypass it.
    const int failures = ++failures_[job];
    auto* timer = new QTimer(this);
    timer->setSingleShot(true);
    cooling_.insert(job, timer);
    const int delay = failures == 1 ? 1000 : failures == 2 ? 4000 : 60000;
    connect(timer, &QTimer::timeout, this, [this, job, failures, timer] {
        timer->deleteLater();
        cooling_.remove(job);
        if (failures > 2 || !job.first.allowed()) {
            failures_.remove(job);
            return;
        }
        enqueue(job, Priority::Background);
        dispatch();
    });
    timer->start(delay);
}

void NewsHeadlineService::finish(const Job& job, bool ok, QString translated, const QString& detected) {
    const auto& [key, target] = job;
    translated = translated.trimmed();
    auto* entry = entries_.object(key);
    if (!entry || !key.allowed()) {
        failures_.remove(job);
        return;
    }
    NewsHeadline& result = *entry;
    if (!ok || translated.isEmpty() || translated == key.original.trimmed() || translated == result.english ||
        translated == result.simplified) {
        retry_later(job);
        return;
    }
    failures_.remove(job);
    if (target == QLatin1String("en"))
        result.english = translated;
    else
        result.simplified = translated;

    // The local detector groups all Han text under zh and can mistake
    // short Latin headlines for English. Correct only a reused original.
    QString missing;
    if (!detected.isEmpty() && detected != QLatin1String("auto")) {
        if (result.simplified == result.original && detected != QLatin1String("zh") &&
            detected != QLatin1String("zh-CN") && detected != QLatin1String("zh-Hans")) {
            result.simplified.clear();
            missing = QStringLiteral("zh-CN");
        } else if (result.english == result.original && detected != QLatin1String("en")) {
            result.english.clear();
            missing = QStringLiteral("en");
        }
    }
    // Keep both targets, including partial results, through the 30-day history window.
    const QJsonObject obj{{"en", result.english}, {"zh-CN", result.simplified}};
    CacheManager::instance().put(key.cache_key(), QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)),
                                 35 * 86400, "news_headlines");
    if (!missing.isEmpty())
        enqueue({key, missing}, Priority::Visible);
    emit updated(key.feed_id, key.original);
}

} // namespace fincept::services
