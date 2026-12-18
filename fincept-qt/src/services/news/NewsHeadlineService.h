#pragma once

#include <QCache>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <utility>

namespace fincept::services {

struct NewsArticle;
struct RSSFeed;

struct NewsHeadline {
    QString original;
    QString english;
    QString simplified;

    QStringList lines(bool with_original = false) const;
};

/// Shared by news views on the GUI thread. lookup() never triggers translation.
class NewsHeadlineService : public QObject {
    Q_OBJECT
  public:
    enum class Priority { Visible, Background };
    using Reply = std::function<void(bool, QString, QString)>;
    using Translate = std::function<void(const QString&, const QString&, Reply)>;

    static NewsHeadlineService& instance();
    explicit NewsHeadlineService(Translate translate, int timeout_ms = 25000);
    static bool auto_translate(const RSSFeed& feed);
    bool set_auto_translate(const RSSFeed& feed, bool enabled);
    /// Persistent cache only. Safe for a history search on a worker thread.
    static NewsHeadline cached(const NewsArticle& article);
    /// Prepare once per search pass, never triggering translation.
    static std::function<bool(const NewsArticle&)> cached_matcher(const QString& text);
    NewsHeadline request(const NewsArticle& article, Priority priority = Priority::Visible);
    /// Defer all automatic requests while the translation endpoint throttles us.
    void pause_requests(int delay_ms);
    NewsHeadline lookup(const NewsArticle& article) const;

  signals:
    void consent_changed(const QString& feed_id);
    void updated(const QString& feed_id, const QString& headline);

  private:
    struct Key {
        QString feed_id;
        bool public_feed;
        QString original;
        bool operator==(const Key&) const = default;
        friend size_t qHash(const Key& key, size_t seed = 0) noexcept {
            return qHashMulti(seed, key.feed_id, key.public_feed, key.original);
        }
        QString cache_key() const;
        bool allowed() const;
    };
    using Job = std::pair<Key, QString>; // one target per headline
    void enqueue(const Job& job, Priority priority);
    void dispatch();
    void retry_later(const Job& job);
    void finish(const Job& job, bool ok, QString translated, const QString& detected);

    Translate translate_;
    QCache<Key, NewsHeadline> entries_{4096};
    int timeout_ms_;
    QTimer pause_;
    QList<Job> pending_;
    QHash<Job, QTimer*> active_;
    QHash<Job, QTimer*> cooling_;
    QHash<Job, int> failures_;
};

} // namespace fincept::services
