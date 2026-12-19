#include "services/news/NewsHeadlineService.h"

#include "core/config/RssHeadlineConsent.h"
#include "services/news/NewsLanguage.h"
#include "services/news/NewsService.h"
#include "storage/cache/CacheManager.h"
#include "storage/sqlite/CacheDatabase.h"
#include "core/logging/Logger.h"

#include <QCoreApplication>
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
    reads_.setMaxThreadCount(1);
    writes_.setMaxThreadCount(1); // preserve partial-to-complete write order without blocking reads
    if (auto* app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this, [this] {
            stopping_ = true;
            reads_.clear();
            if (!writes_.waitForDone(2000))
                LOG_WARN("NewsHeadlines", "Pending headline writes at shutdown");
        });
    }
    pause_.setSingleShot(true);
    pause_.setTimerType(Qt::PreciseTimer);
    connect(&pause_, &QTimer::timeout, this, &NewsHeadlineService::dispatch);
}

NewsHeadlineService::~NewsHeadlineService() {
    reads_.waitForDone();
    writes_.waitForDone();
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
        for (const auto& key : loading_.keys())
            if (!key.public_feed && key.feed_id == id)
                loading_.remove(key);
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

std::function<bool(const NewsArticle&)> NewsHeadlineService::cached_matcher(const QString& text, Snapshot pending) {
    // Avoid a cache DB round trip per article across a month of history.
    // The JSON text only narrows candidate keys. Always re-check the actual
    // fields through cached() with the current title and consent.
    const auto json = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    const auto literal = QString::fromUtf8(json.sliced(2, json.size() - 4)); // strip [" and "]
    auto found = CacheManager::instance().keys_containing(QStringLiteral("news_headlines"), literal);
    if (found.is_err())
        LOG_WARN("NewsHeadlines", "Headline cache search unavailable: " + QString::fromStdString(found.error()));
    QSet<QString> keys = found.is_ok() ? std::move(found.value()) : QSet<QString>{};
    return [text, keys = std::move(keys), pending = std::move(pending)](const NewsArticle& article) {
        if ((keys.isEmpty() && pending.isEmpty()) || article.feed_id.isEmpty())
            return false;
        const Key key{article.feed_id, article.public_feed, article.headline};
        const auto digest = key.cache_key();
        const auto it = pending.constFind(digest);
        if (it == pending.cend() && !keys.contains(digest))
            return false;
        if (!key.allowed())
            return false;
        const auto pair = it == pending.cend() ? cached(article) : *it;
        return pair.english.contains(text, Qt::CaseInsensitive) || pair.simplified.contains(text, Qt::CaseInsensitive);
    };
}

NewsHeadline NewsHeadlineService::lookup(const NewsArticle& article) const {
    const Key key{article.feed_id, article.public_feed, article.headline};
    if (key.allowed()) {
        if (const auto* entry = entries_.object(key))
            return *entry;
    }
    return {article.headline, {}, {}};
}

NewsHeadline NewsHeadlineService::request(const NewsArticle& article, Priority priority) {
    const Key key{article.feed_id, article.public_feed, article.headline};
    const NewsHeadline original{article.headline, {}, {}};
    if (stopping_ || !key.allowed())
        return original;
    if (const auto* entry = entries_.object(key)) {
        prepare(key, article.lang, *entry, priority);
    } else if (auto it = loading_.find(key); it != loading_.end()) {
        if (priority == Priority::Visible)
            it->priority = priority;
    } else if (pending_writes_.contains(key.cache_key())) {
        prepare(key, article.lang, pending_writes_.value(key.cache_key()), priority);
    } else if (!CacheDatabase::instance().is_open()) {
        prepare(key, article.lang, original, priority);
    } else {
        const auto token = ++next_token_;
        loading_.insert(key, {token, priority});
        reads_.start([this, key, token, lang = article.lang] {
            NewsArticle identity;
            identity.feed_id = key.feed_id;
            identity.public_feed = key.public_feed;
            identity.headline = key.original;
            const auto pair = cached(identity);
            QMetaObject::invokeMethod(this, [this, key, token, lang, pair] {
                const auto load = loading_.find(key);
                if (load == loading_.end() || load->token != token)
                    return;
                const auto priority = load->priority;
                loading_.erase(load);
                if (!key.allowed())
                    return;
                prepare(key, lang, pair, priority);
                if (!pair.english.isEmpty() || !pair.simplified.isEmpty())
                    emit updated(key.feed_id, key.original);
            }, Qt::QueuedConnection);
        }, priority == Priority::Visible ? 1 : 0);
    }
    return lookup(article);
}

void NewsHeadlineService::prepare(const Key& key, const QString& lang, NewsHeadline pair, Priority priority) {
    if (!entries_.contains(key)) {
        if (pair.english.isEmpty() && pair.simplified.isEmpty()) {
            const auto detected = news_lang::detect(key.original, lang).code;
            if (detected == QLatin1String("en"))
                pair.english = key.original;
            if (detected == QLatin1String("zh"))
                pair.simplified = key.original;
        }
        entries_.insert(key, new NewsHeadline(pair));
    }
    if (pair.english.isEmpty())
        enqueue({key, QStringLiteral("en")}, priority);
    if (pair.simplified.isEmpty())
        enqueue({key, QStringLiteral("zh-CN")}, priority);
    dispatch();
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
    while (!stopping_ && (local_ || !pause_.isActive()) && active_.size() < 3 && !pending_.isEmpty()) {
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
        if (!local_) {
            translate_(job.first.original, job.second, reply);
            continue;
        }
        local_(job.first.original, job.second,
               [self = QPointer(this), job, timer = QPointer(deadline), reply](
                   bool ok, QString text, const QString& detected) {
                   // The user may have revoked RSS consent while inference was running.
                   if (!self || !timer || self->active_.value(job) != timer || self->stopping_ || !job.first.allowed())
                       return;
                   if (ok && !text.trimmed().isEmpty() && text.trimmed() != job.first.original.trimmed()) {
                       reply(true, std::move(text), detected);
                   } else if (self->pause_.isActive()) {
                       reply(false, {}, {});
                   } else {
                       timer->start(self->timeout_ms_);
                       self->translate_(job.first.original, job.second, reply);
                   }
               });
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
    timer->start(qMax(delay, pause_.remainingTime()));
}

void NewsHeadlineService::finish(const Job& job, bool ok, QString translated, const QString& detected) {
    const auto& [key, target] = job;
    translated = translated.trimmed();
    auto* entry = entries_.object(key);
    if (stopping_ || !entry || !key.allowed()) {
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
    persist(key, result, 2);
    if (!missing.isEmpty())
        enqueue({key, missing}, Priority::Visible);
    emit updated(key.feed_id, key.original);
}

void NewsHeadlineService::persist(const Key& key, const NewsHeadline& pair, int retries) {
    const auto digest = key.cache_key();
    // Keep failed writes searchable, bounded like the visible cache even
    // when the storage layer is unavailable for the whole session.
    if (pending_writes_.size() >= entries_.maxCost() && !pending_writes_.contains(digest))
        pending_writes_.erase(pending_writes_.begin());
    pending_writes_.insert(digest, pair);
    if (!CacheDatabase::instance().is_open())
        return;
    writes_.start([this, key, digest, pair, retries] {
        const QJsonObject obj{{"en", pair.english}, {"zh-CN", pair.simplified}};
        const auto json = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        const auto result = CacheManager::instance().put_checked(digest, json, 35 * 86400, "news_headlines");
        if (result.is_err())
            LOG_WARN("NewsHeadlines", "Headline cache write failed: " + QString::fromStdString(result.error()));
        QMetaObject::invokeMethod(this, [this, key, digest, pair, retries, ok = result.is_ok()] {
            const auto current = pending_writes_.value(digest);
            if (current.english != pair.english || current.simplified != pair.simplified)
                return; // a more complete translation superseded this write
            if (ok) {
                pending_writes_.remove(digest);
            } else if (retries > 0) {
                QTimer::singleShot(1000, this, [this, key, digest, pair, retries] {
                    const auto current = pending_writes_.value(digest);
                    if (current.english == pair.english && current.simplified == pair.simplified)
                        persist(key, pair, retries - 1);
                });
            }
        }, Qt::QueuedConnection);
    });
}

} // namespace fincept::services
