#pragma once

#include "services/news/NewsHeadlineService.h"
#include "storage/repositories/NewsArticleRepository.h"

namespace fincept::services {

/// Build once on the filtering worker for both the live feed and its history.
inline NewsArticleRepository::Matcher news_search_matcher(const QString& text, bool bilingual = true,
                                                          NewsHeadlineService::Snapshot pending = {}) {
    if (!bilingual || text.isEmpty())
        return NewsArticleRepository::search_matcher(text);
    return NewsArticleRepository::search_matcher(text, NewsHeadlineService::cached_matcher(text, std::move(pending)));
}

} // namespace fincept::services
