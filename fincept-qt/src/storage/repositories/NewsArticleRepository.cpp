#include "storage/repositories/NewsArticleRepository.h"

#include "core/logging/Logger.h"
#include "storage/sqlite/Database.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>
#include <cstdint>

namespace fincept {

using fincept::services::Impact;
using fincept::services::NewsArticle;
using fincept::services::Priority;
using fincept::services::Sentiment;
using fincept::services::SourceFlag;
using fincept::services::ThreatLevel;

// ── Singleton ────────────────────────────────────────────────────────────────

NewsArticleRepository& NewsArticleRepository::instance() {
    static NewsArticleRepository s;
    return s;
}

// ── Helpers: enum ↔ string ───────────────────────────────────────────────────

static QString priority_str(Priority p) {
    switch (p) {
        case Priority::FLASH:
            return "FLASH";
        case Priority::URGENT:
            return "URGENT";
        case Priority::BREAKING:
            return "BREAKING";
        default:
            return "ROUTINE";
    }
}

static Priority priority_from(const QString& s) {
    if (s == "FLASH")
        return Priority::FLASH;
    if (s == "URGENT")
        return Priority::URGENT;
    if (s == "BREAKING")
        return Priority::BREAKING;
    return Priority::ROUTINE;
}

static QString sentiment_str(Sentiment s) {
    switch (s) {
        case Sentiment::BULLISH:
            return "BULLISH";
        case Sentiment::BEARISH:
            return "BEARISH";
        default:
            return "NEUTRAL";
    }
}

static Sentiment sentiment_from(const QString& s) {
    if (s == "BULLISH")
        return Sentiment::BULLISH;
    if (s == "BEARISH")
        return Sentiment::BEARISH;
    return Sentiment::NEUTRAL;
}

static QString impact_str(Impact i) {
    switch (i) {
        case Impact::HIGH:
            return "HIGH";
        case Impact::MEDIUM:
            return "MEDIUM";
        default:
            return "LOW";
    }
}

static Impact impact_from(const QString& s) {
    if (s == "HIGH")
        return Impact::HIGH;
    if (s == "MEDIUM")
        return Impact::MEDIUM;
    return Impact::LOW;
}

static QString threat_level_str(ThreatLevel l) {
    switch (l) {
        case ThreatLevel::CRITICAL:
            return "CRITICAL";
        case ThreatLevel::HIGH:
            return "HIGH";
        case ThreatLevel::MEDIUM:
            return "MEDIUM";
        case ThreatLevel::LOW:
            return "LOW";
        default:
            return "INFO";
    }
}

static ThreatLevel threat_level_from(const QString& s) {
    if (s == "CRITICAL")
        return ThreatLevel::CRITICAL;
    if (s == "HIGH")
        return ThreatLevel::HIGH;
    if (s == "MEDIUM")
        return ThreatLevel::MEDIUM;
    if (s == "LOW")
        return ThreatLevel::LOW;
    return ThreatLevel::INFO;
}

// ── Row mapper ───────────────────────────────────────────────────────────────

NewsArticle NewsArticleRepository::map_row(QSqlQuery& q) {
    NewsArticle a;
    a.id = q.value(0).toString();
    a.headline = q.value(1).toString();
    a.summary = q.value(2).toString();
    a.source = q.value(3).toString();
    a.region = q.value(4).toString();
    a.category = q.value(5).toString();
    a.link = q.value(6).toString();
    a.sort_ts = q.value(7).toLongLong();
    a.priority = priority_from(q.value(8).toString());
    a.sentiment = sentiment_from(q.value(9).toString());
    a.impact = impact_from(q.value(10).toString());
    a.tier = q.value(12).toInt();
    a.lang = q.value(13).toString();
    a.threat.level = threat_level_from(q.value(14).toString());
    a.threat.category = q.value(15).toString();
    a.threat.confidence = q.value(16).toDouble();
    a.source_flag = static_cast<SourceFlag>(q.value(17).toInt());

    a.feed_id = q.value(18).toString();
    a.public_feed = q.value(19).toBool();
    if (!q.isNull(20))
        a.detail_text = q.value(20).toString();

    // tickers: stored as JSON array string
    const QString tickers_json = q.value(11).toString();
    if (!tickers_json.isEmpty()) {
        const QJsonArray arr = QJsonDocument::fromJson(tickers_json.toUtf8()).array();
        for (const auto& v : arr)
            a.tickers << v.toString();
    }
    // Rows read without the v058 columns: tone unknown (sentiment_scored stays
    // false), so a stored BULLISH label is never averaged in as +0.5.
    return a;
}

NewsArticle NewsArticleRepository::map_row_ext(QSqlQuery& q) {
    NewsArticle a = map_row(q);
    const QVariant score = q.value(21);
    if (!score.isNull()) {
        a.sentiment_score = score.toDouble();
        a.sentiment_scored = true;
    }
    a.event_type = q.value(22).toString();
    const QString conf_json = q.value(23).toString();
    if (!conf_json.isEmpty()) {
        const QJsonArray arr = QJsonDocument::fromJson(conf_json.toUtf8()).array();
        for (const auto& v : arr)
            a.ticker_confidence.append(v.toDouble());
        if (a.ticker_confidence.size() != a.tickers.size())
            a.ticker_confidence.clear(); // inconsistent: treat as unknown
    }
    const QString unv_json = q.value(24).toString();
    if (!unv_json.isEmpty()) {
        for (const auto& v : QJsonDocument::fromJson(unv_json.toUtf8()).array())
            a.unverified_tickers << v.toString();
    }
    return a;
}

bool NewsArticleRepository::has_analytics_columns() const {
    const int known = analytics_columns_.load(std::memory_order_relaxed);
    if (known >= 0)
        return known == 1;
    bool present = false;
    auto info = db().execute("PRAGMA table_info(news_articles)", {});
    if (info.is_ok()) {
        auto& q = info.value();
        while (q.next()) {
            if (q.value(1).toString() == QLatin1String("ticker_conf")) {
                present = true;
                break;
            }
        }
    }
    if (present) // a later migration run can still add them — only cache "yes"
        analytics_columns_.store(1, std::memory_order_relaxed);
    return present;
}

QString NewsArticleRepository::select_columns(const QString& alias) const {
    static const char* const base_cols[] = {"id",          "headline",     "summary",     "source",    "region",
                                            "category",    "link",         "sort_ts",     "priority",  "sentiment",
                                            "impact",      "tickers",      "tier",        "lang",      "threat_level",
                                            "threat_cat",  "threat_conf",  "source_flag", "feed_id", "public_feed",
                                            "detail_text"};
    static const char* const ext_cols[] = {"sentiment_score", "event_type", "ticker_conf", "unverified_tickers"};
    const QString prefix = alias.isEmpty() ? QString() : alias + QLatin1Char('.');
    QStringList cols;
    for (const char* c : base_cols)
        cols << prefix + QLatin1String(c);
    if (has_analytics_columns())
        for (const char* c : ext_cols)
            cols << prefix + QLatin1String(c);
    return cols.join(QStringLiteral(", "));
}

// ── upsert_batch ─────────────────────────────────────────────────────────────

namespace {
QString nar_json_strings(const QStringList& list) {
    QJsonArray arr;
    for (const auto& s : list)
        arr.append(s);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}
QString nar_json_numbers(const QVector<double>& list) {
    QJsonArray arr;
    for (double d : list)
        arr.append(std::round(d * 100.0) / 100.0);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}
} // namespace

Result<void> NewsArticleRepository::upsert_batch(const QVector<NewsArticle>& articles) {
    return store_batch(articles, true);
}

Result<bool> NewsArticleRepository::toggle_saved(const NewsArticle& snapshot) {
    auto inserted = store_batch({snapshot}, false);
    if (inserted.is_err())
        return Result<bool>::err(inserted.error());
    return toggle_saved(snapshot.id);
}

Result<void> NewsArticleRepository::store_batch(const QVector<NewsArticle>& articles, bool replace_existing) {
    if (articles.isEmpty())
        return Result<void>::ok();

    const bool ext = has_analytics_columns();
    auto& database = db();
    auto bt = database.begin_transaction();
    if (bt.is_err())
        return bt;

    // Keep first-seen time, seen/saved state and attribution. Only a fresh
    // copy from the same source may replace the text and its consent scope.
    // Avoid firing the FTS update trigger on unchanged refreshes.
    QString sql = QStringLiteral("INSERT INTO news_articles "
                                 "(id, headline, summary, source, region, category, link, sort_ts, "
                                 "priority, sentiment, impact, tickers, tier, lang, "
                                 "threat_level, threat_cat, threat_conf, source_flag, feed_id, public_feed, detail_text");
    sql += ext ? QStringLiteral(", sentiment_score, event_type, ticker_conf, unverified_tickers) "
                                "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) ")
               : QStringLiteral(") VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) ");
    if (!replace_existing) {
        sql += QStringLiteral("ON CONFLICT(id) DO NOTHING");
    } else {
        sql += QStringLiteral("ON CONFLICT(id) DO UPDATE SET "
                              "headline = excluded.headline, summary = excluded.summary, detail_text = excluded.detail_text, "
                              "feed_id = excluded.feed_id, public_feed = excluded.public_feed, "
                              "priority = excluded.priority, sentiment = excluded.sentiment, impact = excluded.impact, "
                              "tickers = excluded.tickers, lang = excluded.lang, threat_level = excluded.threat_level, "
                              "threat_cat = excluded.threat_cat, threat_conf = excluded.threat_conf ");
        if (ext)
            sql += QStringLiteral(", sentiment_score = excluded.sentiment_score, event_type = excluded.event_type, "
                                  "ticker_conf = excluded.ticker_conf, unverified_tickers = excluded.unverified_tickers ");
        sql += QStringLiteral("WHERE source IS excluded.source AND ("
                              "headline IS NOT excluded.headline OR summary IS NOT excluded.summary OR "
                              "detail_text IS NOT excluded.detail_text OR feed_id IS NOT excluded.feed_id OR "
                              "public_feed IS NOT excluded.public_feed");
        if (ext)
            sql += QStringLiteral(" OR COALESCE(ticker_conf, '') = ''"); // re-tag pre-v058 rows once
        sql += QLatin1Char(')');
    }

    int written = 0;
    for (const auto& a : articles) {
        QVariantList params{a.id,
                            a.headline,
                            a.summary,
                            a.source,
                            a.region,
                            a.category,
                            a.link,
                            static_cast<qint64>(a.sort_ts),
                            priority_str(a.priority),
                            sentiment_str(a.sentiment),
                            impact_str(a.impact),
                            nar_json_strings(a.tickers),
                            a.tier,
                            a.lang,
                            threat_level_str(a.threat.level),
                            a.threat.category,
                            a.threat.confidence,
                            static_cast<int>(a.source_flag),
                            a.feed_id,
                            a.public_feed,
                            a.detail_text};
        if (ext) {
            params << (a.sentiment_scored ? QVariant(a.sentiment_score) : QVariant(QMetaType(QMetaType::Double)))
                   << a.event_type
                   // Always a JSON array (at least "[]"): non-empty marks the row as tagged.
                   << nar_json_numbers(a.ticker_confidence.size() == a.tickers.size() ? a.ticker_confidence
                                                                                      : QVector<double>(a.tickers.size(), 0.0))
                   << nar_json_strings(a.unverified_tickers);
        }
        auto r = database.execute(sql, params);
        if (r.is_ok())
            ++written;
    }

    auto ct = database.commit();
    if (ct.is_err()) {
        database.rollback();
        return ct;
    }

    LOG_DEBUG("NewsArticleRepo", QString("upsert_batch: %1 / %2 written").arg(written).arg(articles.size()));
    return Result<void>::ok();
}

// ── load_recent ──────────────────────────────────────────────────────────────

Result<QVector<NewsArticle>> NewsArticleRepository::load_recent(int64_t since_ts, const QString& category,
                                                                int limit) const {
    const bool ext = has_analytics_columns();
    const QString cols = select_columns();
    if (category.isEmpty()) {
        return query_list(QStringLiteral("SELECT %1 FROM news_articles WHERE sort_ts >= ? ORDER BY sort_ts DESC LIMIT ?")
                              .arg(cols),
                          {static_cast<qint64>(since_ts), limit}, ext ? map_row_ext : map_row);
    }
    return query_list(
        QStringLiteral("SELECT %1 FROM news_articles WHERE sort_ts >= ? AND category = ? ORDER BY sort_ts DESC LIMIT ?")
            .arg(cols),
        {static_cast<qint64>(since_ts), category, limit}, ext ? map_row_ext : map_row);
}

// ── count ────────────────────────────────────────────────────────────────────

int NewsArticleRepository::count() const {
    auto r = db().execute("SELECT COUNT(*) FROM news_articles", {});
    if (r.is_err())
        return 0;
    auto& q = r.value();
    return q.next() ? q.value(0).toInt() : 0;
}

// ── prune_older_than ─────────────────────────────────────────────────────────

Result<void> NewsArticleRepository::prune_older_than(int64_t cutoff_ts) {
    // Bookmarked ("saved") articles are the user's own collection — retention must
    // not delete them. The `saved` column is added at runtime by ensure_saved_column()
    // (there is no migration), so prune can run before it exists: ask the schema
    // rather than assuming, and fall back to the plain delete (no column = nothing
    // can have been bookmarked yet).
    bool has_saved_column = false;
    { // scoped: the PRAGMA statement must be finished before the DELETE runs
        auto info = db().execute("PRAGMA table_info(news_articles)", {});
        if (info.is_ok()) {
            auto& q = info.value();
            while (q.next()) {
                if (q.value(1).toString() == QLatin1String("saved")) {
                    has_saved_column = true;
                    break;
                }
            }
        }
    }
    if (has_saved_column) {
        return exec_write("DELETE FROM news_articles WHERE sort_ts < ? AND COALESCE(saved, 0) = 0",
                          {static_cast<qint64>(cutoff_ts)});
    }
    return exec_write("DELETE FROM news_articles WHERE sort_ts < ?", {static_cast<qint64>(cutoff_ts)});
}

// ── ensure_seen_column ───────────────────────────────────────────────────────

void NewsArticleRepository::ensure_seen_column() {
    // ALTER TABLE IF NOT EXISTS is not supported in older SQLite — use a
    // pragma to check if the column already exists before adding it.
    auto r = db().execute("PRAGMA table_info(news_articles)", {});
    if (r.is_err())
        return;
    auto& q = r.value();
    bool has_seen_at = false;
    while (q.next()) {
        if (q.value(1).toString() == "seen_at") {
            has_seen_at = true;
            break;
        }
    }
    if (!has_seen_at)
        exec_raw("ALTER TABLE news_articles ADD COLUMN seen_at INTEGER");
}

// ── mark_seen ────────────────────────────────────────────────────────────────

Result<void> NewsArticleRepository::mark_seen(const QString& id) {
    return exec_write("UPDATE news_articles SET seen_at = ? WHERE id = ? AND seen_at IS NULL",
                      {static_cast<qint64>(QDateTime::currentSecsSinceEpoch()), id});
}

// ── ensure_saved_column ───────────────────────────────────────────────────────

void NewsArticleRepository::ensure_saved_column() {
    auto r = db().execute("PRAGMA table_info(news_articles)", {});
    if (r.is_err())
        return;
    auto& q = r.value();
    bool has_saved = false;
    while (q.next()) {
        if (q.value(1).toString() == "saved") {
            has_saved = true;
            break;
        }
    }
    if (!has_saved)
        exec_raw("ALTER TABLE news_articles ADD COLUMN saved INTEGER DEFAULT 0");
}

// ── toggle_saved ──────────────────────────────────────────────────────────────

Result<bool> NewsArticleRepository::toggle_saved(const QString& id) {
    // Read current state
    auto r = db().execute("SELECT saved FROM news_articles WHERE id = ?", {id});
    if (r.is_err())
        return Result<bool>::err(r.error());
    auto& q = r.value();
    if (!q.next())
        return Result<bool>::err("Article not found");
    bool currently_saved = q.value(0).toInt() != 0;
    bool new_state = !currently_saved;
    auto wr = exec_write("UPDATE news_articles SET saved = ? WHERE id = ?", {new_state ? 1 : 0, id});
    if (wr.is_err())
        return Result<bool>::err(wr.error());
    return Result<bool>::ok(new_state);
}

// ── load_saved ────────────────────────────────────────────────────────────────

Result<QVector<fincept::services::NewsArticle>> NewsArticleRepository::load_saved(int limit) const {
    return query_list(
        QStringLiteral("SELECT %1 FROM news_articles WHERE saved = 1 ORDER BY sort_ts DESC LIMIT ?").arg(select_columns()),
        {limit}, has_analytics_columns() ? map_row_ext : map_row);
}

Result<bool> NewsArticleRepository::is_saved(const QString& id) const {
    auto r = db().execute("SELECT saved FROM news_articles WHERE id = ?", {id});
    if (r.is_err())
        return Result<bool>::err(r.error());
    auto& q = r.value();
    return Result<bool>::ok(q.next() && q.value(0).toInt() != 0);
}

int NewsArticleRepository::saved_count() const {
    auto r = db().execute("SELECT COUNT(*) FROM news_articles WHERE saved = 1", {});
    if (r.is_err())
        return 0;
    auto& q = r.value();
    return q.next() ? q.value(0).toInt() : 0;
}

Result<QVector<NewsVolumeRow>> NewsArticleRepository::hourly_counts(int64_t from, int64_t to) const {
    const bool ext = has_analytics_columns();
    const QString sql =
        ext ? QStringLiteral("SELECT (sort_ts / 3600) * 3600 AS h, COALESCE(category, ''), COALESCE(region, ''), "
                             "COALESCE(lang, ''), COUNT(*), SUM(CASE WHEN sentiment_score IS NULL THEN 0 ELSE 1 END), "
                             "SUM(COALESCE(sentiment_score, 0)) FROM news_articles WHERE sort_ts >= ? AND sort_ts < ? "
                             "GROUP BY h, 2, 3, 4")
            : QStringLiteral("SELECT (sort_ts / 3600) * 3600 AS h, COALESCE(category, ''), COALESCE(region, ''), "
                             "COALESCE(lang, ''), COUNT(*), 0, 0 FROM news_articles WHERE sort_ts >= ? AND sort_ts < ? "
                             "GROUP BY h, 2, 3, 4");
    auto r = db().execute(sql, {static_cast<qint64>(from), static_cast<qint64>(to)});
    if (r.is_err())
        return Result<QVector<NewsVolumeRow>>::err(r.error());
    // Fold the (hour, category, region, lang) groups into one row per dimension.
    QHash<QString, NewsVolumeRow> rows;
    auto add = [&rows](qint64 h, const QString& dim, const QString& key, int n, int scored, double sum) {
        const QString k = QString::number(h) + QLatin1Char('|') + dim + QLatin1Char('|') + key;
        auto& row = rows[k];
        row.hour_ts = h;
        row.dim = dim;
        row.key = key;
        row.count += n;
        row.scored += scored;
        row.score_sum += sum;
    };
    auto& q = r.value();
    while (q.next()) {
        const qint64 h = q.value(0).toLongLong();
        const int n = q.value(4).toInt();
        const int scored = q.value(5).toInt();
        const double sum = q.value(6).toDouble();
        add(h, QStringLiteral("all"), QString(), n, scored, sum);
        add(h, QStringLiteral("cat"), q.value(1).toString(), n, scored, sum);
        add(h, QStringLiteral("region"), q.value(2).toString(), n, scored, sum);
        add(h, QStringLiteral("lang"), q.value(3).toString(), n, scored, sum);
    }
    QVector<NewsVolumeRow> out;
    out.reserve(rows.size());
    for (auto it = rows.cbegin(); it != rows.cend(); ++it)
        out.append(it.value());
    return Result<QVector<NewsVolumeRow>>::ok(std::move(out));
}

// ── save_analysis / load_analysis ─────────────────────────────────────────────

Result<void> NewsArticleRepository::save_analysis(const QString& url, const QString& analysis_json) const {
    return exec_write("INSERT OR REPLACE INTO news_analysis (url, analysis_json, created_at) "
                      "VALUES (?, ?, strftime('%s','now'))",
                      {url, analysis_json});
}

Result<QString> NewsArticleRepository::load_analysis(const QString& url) const {
    auto r = db().execute("SELECT analysis_json FROM news_analysis WHERE url = ?", {url});
    if (r.is_err())
        return Result<QString>::err(r.error());
    auto& q = r.value();
    if (!q.next())
        return Result<QString>::ok({}); // none stored — not an error
    return Result<QString>::ok(q.value(0).toString());
}

NewsArticleRepository::Matcher NewsArticleRepository::search_matcher(const QString& text, Matcher translated) {
    return [text, translated = std::move(translated)](const NewsArticle& article) {
        if (text.isEmpty() || article.headline.contains(text, Qt::CaseInsensitive) ||
            article.summary.contains(text, Qt::CaseInsensitive) || article.source.contains(text, Qt::CaseInsensitive))
            return true;
        for (const auto& ticker : article.tickers)
            if (ticker.contains(text, Qt::CaseInsensitive))
                return true;
        return translated && translated(article);
    };
}

Result<QVector<NewsArticle>> NewsArticleRepository::search_fts(const QString& query, int64_t since_ts, int limit,
                                                               Matcher matches) const {
    // A custom matcher can find translations outside FTS. Scan the time index
    // once so older ranked results cannot displace a newer match.
    const bool rank_originals = !matches;
    if (!matches)
        matches = search_matcher(query);

    const auto mapper = has_analytics_columns() ? map_row_ext : map_row;
    QVector<NewsArticle> result;
    QSet<QString> seen;
    // Keep ranked FTS5 hits first. Quote the literal search text, which can
    // include operators or punctuation. A build without FTS5 goes straight to
    // the same time-index pass used to supplement the ranked results.
    if (rank_originals && !query.isEmpty() && limit > 0) {
        const auto sql = QStringLiteral("SELECT %1 FROM news_fts f JOIN news_articles a ON a.rowid = f.rowid "
                                        "WHERE news_fts MATCH ? AND a.sort_ts >= ? ORDER BY rank LIMIT ?")
                             .arg(select_columns(QStringLiteral("a")));
        QSqlQuery ranked(db().connection());
        ranked.setForwardOnly(true);
        if (ranked.prepare(sql)) {
            QString phrase = query;
            phrase.replace('"', QStringLiteral("\"\""));
            ranked.addBindValue(QLatin1Char('"') + phrase + QLatin1Char('"'));
            ranked.addBindValue(static_cast<qint64>(since_ts));
            ranked.addBindValue(limit);
            if (ranked.exec()) {
                while (ranked.next()) {
                    auto article = mapper(ranked);
                    if (matches(article)) {
                        seen.insert(article.id);
                        result.append(std::move(article));
                    }
                }
            }
        }
    }
    if (result.size() >= limit)
        return Result<QVector<NewsArticle>>::ok(std::move(result));

    // FTS5 cannot see cached translations, ticker tags or substrings inside a
    // Chinese token. Stream the time index, applying the cap to *matches*, not
    // to recent candidates. Only matching articles need full text and analytics.
    QSqlQuery rows(db().connection());
    rows.setForwardOnly(true);
    rows.prepare(QStringLiteral("SELECT id, headline, summary, source, tickers, feed_id, public_feed "
                                "FROM news_articles WHERE sort_ts >= ? ORDER BY sort_ts DESC"));
    rows.addBindValue(static_cast<qint64>(since_ts));
    if (!rows.exec())
        return Result<QVector<NewsArticle>>::err(rows.lastError().text().toStdString());

    QSqlQuery fetch(db().connection());
    if (!fetch.prepare(QStringLiteral("SELECT %1 FROM news_articles WHERE id = ?").arg(select_columns())))
        return Result<QVector<NewsArticle>>::err(fetch.lastError().text().toStdString());
    while (result.size() < limit && rows.next()) {
        if (seen.contains(rows.value(0).toString()))
            continue;
        NewsArticle article;
        article.headline = rows.value(1).toString();
        article.summary = rows.value(2).toString();
        article.source = rows.value(3).toString();
        for (const auto& value : QJsonDocument::fromJson(rows.value(4).toByteArray()).array())
            article.tickers.append(value.toString());
        article.feed_id = rows.value(5).toString();
        article.public_feed = rows.value(6).toBool();
        if (!matches(article))
            continue;
        fetch.bindValue(0, rows.value(0));
        if (!fetch.exec() || !fetch.next())
            return Result<QVector<NewsArticle>>::err(fetch.lastError().text().toStdString());
        result.append(mapper(fetch));
    }
    if (rows.lastError().isValid())
        return Result<QVector<NewsArticle>>::err(rows.lastError().text().toStdString());
    return Result<QVector<NewsArticle>>::ok(std::move(result));
}

// ── load_seen_ids ─────────────────────────────────────────────────────────────

Result<QSet<QString>> NewsArticleRepository::load_seen_ids(int64_t since_ts, int limit) const {
    // ORDER BY before LIMIT so the cap keeps the *newest* seen IDs — those are
    // the ones the feed model can still be showing.
    auto r = db().execute(since_ts > 0 ? "SELECT id FROM news_articles WHERE seen_at IS NOT NULL AND sort_ts >= ? "
                                         "ORDER BY sort_ts DESC LIMIT ?"
                                       : "SELECT id FROM news_articles WHERE seen_at IS NOT NULL "
                                         "ORDER BY sort_ts DESC LIMIT ?",
                          since_ts > 0 ? QVariantList{static_cast<qint64>(since_ts), limit} : QVariantList{limit});
    if (r.is_err())
        return Result<QSet<QString>>::err(r.error());
    QSet<QString> ids;
    auto& q = r.value();
    while (q.next())
        ids.insert(q.value(0).toString());
    return Result<QSet<QString>>::ok(std::move(ids));
}

} // namespace fincept
