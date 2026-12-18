#include "services/news/NewsHeadlineService.h"

#include "services/news/NewsLanguage.h"
#include "services/news/NewsService.h"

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

NewsHeadlineService::NewsHeadlineService(Translate translate) : translate_(std::move(translate)) {}

NewsHeadline NewsHeadlineService::lookup(const NewsArticle& article) const {
    if (!article.public_feed || article.feed_id.isEmpty())
        return {article.headline, {}, {}};
    return entries_.value({article.feed_id, article.headline}, {article.headline, {}, {}});
}

NewsHeadline NewsHeadlineService::request(const NewsArticle& article) {
    const auto key = std::make_pair(article.feed_id, article.headline);
    if (!article.public_feed || article.feed_id.isEmpty() || article.headline.trimmed().isEmpty() ||
        entries_.contains(key))
        return lookup(article);

    // The article language also takes the summary into account. Use it only
    // as a hint when the headline gives too little evidence on its own.
    const QString lang = news_lang::detect(article.headline, article.lang).code;
    NewsHeadline initial{article.headline, {}, {}};
    if (lang == QLatin1String("en"))
        initial.english = article.headline;
    if (lang == QLatin1String("zh"))
        initial.simplified = article.headline;
    entries_.insert(key, initial);

    if (initial.english.isEmpty())
        request_target(key, QStringLiteral("en"));
    if (initial.simplified.isEmpty())
        request_target(key, QStringLiteral("zh-CN"));
    return lookup(article);
}

void NewsHeadlineService::request_target(const Key& key, const QString& target) {
    translate_(key.second, target, [self = QPointer(this), key, target](bool ok, QString translated, QString detected) {
        translated = translated.trimmed();
        if (!self || !ok || translated.isEmpty() || translated == key.second.trimmed())
            return;
        NewsHeadline& result = self->entries_[key];
        if (translated == result.english || translated == result.simplified)
            return;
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
        emit self->updated(key.first, key.second);
        if (self && !missing.isEmpty())
            self->request_target(key, missing);
    });
}

} // namespace fincept::services
