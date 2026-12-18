#pragma once

#include "services/equity/EquityResearchService.h"
#include "services/news/NewsService.h"

namespace fincept::services {

// Only the built-in company news providers produce these results. The
// sentiment panel consumes the same Auto results. Never infer publication
// consent from a publisher name, URL or symbol, or pass through the search.
inline services::NewsArticle equity_headline(const QString& title, const QString& publisher,
                                             services::equity::NewsProvider provider) {
    services::NewsArticle article;
    article.headline = title;
    switch (provider) {
        case services::equity::NewsProvider::Auto:
            article.feed_id = QStringLiteral("equity:auto:") + publisher;
            break;
        case services::equity::NewsProvider::NewsApi:
            article.feed_id = QStringLiteral("equity:newsapi:") + publisher;
            break;
    }
    article.public_feed = !article.feed_id.isEmpty();
    return article;
}

} // namespace fincept::services
