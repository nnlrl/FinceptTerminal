#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>

#include <functional>
#include <utility>

namespace fincept::services {

struct NewsArticle;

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
    using Reply = std::function<void(bool, QString, QString)>;
    using Translate = std::function<void(const QString&, const QString&, Reply)>;

    static NewsHeadlineService& instance();
    explicit NewsHeadlineService(Translate translate);
    NewsHeadline request(const NewsArticle& article);
    NewsHeadline lookup(const NewsArticle& article) const;

  signals:
    void updated(const QString& feed_id, const QString& headline);

  private:
    using Key = std::pair<QString, QString>; // feed id and exact original text
    void request_target(const Key& key, const QString& target);

    Translate translate_;
    QHash<Key, NewsHeadline> entries_;
};

} // namespace fincept::services
