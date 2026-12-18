#include "core/config/AppSettings.h"
#include "services/news/NewsSearch.h"
#include "storage/repositories/NewsArticleRepository.h"
#include "storage/sqlite/CacheDatabase.h"
#include "storage/sqlite/migrations/MigrationRunner.h"

#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace fincept;
using namespace fincept::services;

class TestNewsSearch : public QObject {
    Q_OBJECT

    QTemporaryDir tmp_;
    NewsArticleRepository& repo_ = NewsArticleRepository::instance();

    Result<QVector<NewsArticle>> history(const QString& query, qint64 since = 0, int limit = 500) {
        return repo_.search_fts(query, since, limit, news_search_matcher(query));
    }

  private slots:
    void initTestCase() {
        QVERIFY(tmp_.isValid());
        const QString root = qEnvironmentVariable("NNL_TEST_SEARCH_RESTART", tmp_.path());
        app_settings::use_store_under(root);
        register_migration_v013();
        register_migration_v058();
        if (root == tmp_.path()) {
            auto& db = Database::instance();
            QVERIFY(db.open(root + "/news.db").is_ok());
            QVERIFY(db.exec("INSERT INTO news_articles (id, headline, summary, sort_ts, saved) "
                            "VALUES ('old', 'Old headline', 'Original summary', 1, 1)").is_ok());
            db.close();
        }
        register_migration_v068();
        QVERIFY(Database::instance().open(root + "/news.db").is_ok());
        QVERIFY(CacheDatabase::instance().open(root + "/cache.db").is_ok());
    }

    void cleanupTestCase() {
        CacheDatabase::instance().close();
        Database::instance().close();
    }

    void migrated_bookmark_does_not_infer_permission() {
        const auto rows = repo_.load_saved();
        QVERIFY(rows.is_ok());
        QCOMPARE(rows.value().size(), 1);
        const auto& row = rows.value().first();
        QCOMPARE(row.summary, "Original summary");
        QVERIFY(row.detail_text.isNull());
        QVERIFY(row.feed_id.isEmpty());
        QVERIFY(!row.public_feed);
    }

    void history_and_bookmarks_preserve_feed_identity_and_supplied_detail() {
        NewsArticle story;
        story.id = "saved";
        story.feed_id = "wire";
        story.public_feed = true;
        story.headline = "Inflation report";
        story.summary = "Preview";
        story.detail_text = "Preview\n\nFull body";
        story.sort_ts = 100;
        QVERIFY(repo_.upsert_batch({story}).is_ok());
        QVERIFY(repo_.toggle_saved(story.id).is_ok());
        for (const auto& rows : {repo_.load_recent(100), repo_.load_saved(1), repo_.search_fts("Inflation")}) {
            QVERIFY(rows.is_ok());
            QCOMPARE(rows.value().size(), 1);
            const auto& found = rows.value().first();
            QCOMPARE(found.feed_id, story.feed_id);
            QVERIFY(found.public_feed);
            QCOMPARE(found.detail_text, story.detail_text);
            QCOMPARE(found.summary, story.summary);
        }
    }

    void revised_story_replaces_original_without_losing_bookmark_or_empty_detail() {
        NewsArticle story;
        story.id = "updated";
        story.headline = "Fed holds rates steady";
        story.summary = "Preliminary";
        story.sort_ts = 200;
        story.source = "Banking";
        QVERIFY(repo_.upsert_batch({story}).is_ok());
        QVERIFY(repo_.toggle_saved(story.id).is_ok());
        auto saved = repo_.load_saved();
        QVERIFY(saved.is_ok());
        QVERIFY(saved.value().first().detail_text.isNull());
        QVERIFY(!saved.value().first().public_feed);
        story.feed_id = "bank";
        story.public_feed = true;
        story.detail_text = QStringLiteral("");
        QVERIFY(repo_.upsert_batch({story}).is_ok());
        saved = repo_.load_saved();
        QVERIFY(saved.is_ok());
        QCOMPARE(saved.value().first().feed_id, story.feed_id);
        QVERIFY(!saved.value().first().detail_text.isNull());
        QVERIFY(saved.value().first().detail_text.isEmpty());

        story.headline = "Central bank lifts rates";
        story.summary = "Corrected";
        story.detail_text = "Corrected body";
        QVERIFY(repo_.upsert_batch({story}).is_ok());
        saved = repo_.load_saved();
        QVERIFY(saved.is_ok());
        QCOMPARE(saved.value().first().headline, story.headline);
        QCOMPARE(saved.value().first().summary, story.summary);
        QCOMPARE(saved.value().first().detail_text, story.detail_text);
        QVERIFY(repo_.search_fts("Fed", 100, 1).value().isEmpty());
    }

    void stale_bookmark_does_not_replace_a_new_revision() {
        NewsArticle stale;
        stale.id = "old-detail";
        stale.headline = "Old version";
        stale.sort_ts = 500;
        stale.source = "Daily";
        NewsArticle revised = stale;
        revised.headline = "New version";
        revised.detail_text = "Correction";
        QVERIFY(repo_.upsert_batch({revised}).is_ok());
        QVERIFY(repo_.toggle_saved(stale).is_ok());
        QCOMPARE(repo_.load_saved(1).value().first().detail_text, revised.detail_text);
    }

    void newest_translation_precedes_older_fts_hits() {
        NewsArticle older;
        older.id = "old-rates";
        older.headline = "Policy update";
        older.sort_ts = 501;
        NewsArticle newer = older;
        newer.headline = "政策更新";
        newer.id = "new-rates";
        newer.sort_ts = 502;
        QVERIFY(repo_.upsert_batch({older, newer}).is_ok());
        const auto matches = repo_.search_fts("Policy", 501, 1, [](const auto&) { return true; });
        QVERIFY(matches.is_ok());
        QCOMPARE(matches.value().first().id, newer.id);
    }

    void live_and_history_keep_third_language_originals_and_distinct_sources() {
        NewsArticle first;
        first.id = "fr1";
        first.feed_id = "paris";
        first.public_feed = true;
        first.source = "Paris";
        first.lang = "fr";
        first.headline = "La banque centrale baisse les taux";
        first.sort_ts = 1500;
        first.link = "https://paris.example/1";
        auto second = first;
        second.id = "fr2";
        second.feed_id = "lyon";
        second.source = "Lyon";
        second.link = "https://lyon.example/2";
        second.sort_ts = 1100;
        QVERIFY(repo_.upsert_batch({first, second}).is_ok());
        int calls = 0;
        NewsHeadlineService online([&](QString, QString target, auto reply) {
            ++calls;
            reply(true, target == "en" ? "Central bank lowers rates" : "央行下调利率", "fr");
        });

        QVERIFY(!news_search_matcher("央行")(first));
        QVERIFY(history("央行", 1000).value().isEmpty());
        online.request(first);
        QTRY_COMPARE(NewsHeadlineService::cached(first).simplified, "央行下调利率");
        QVERIFY(!news_search_matcher("央行")(second));
        QCOMPARE(history("央行", 1000, 1).value().size(), 1);
        online.request(second);
        QTRY_COMPARE(NewsHeadlineService::cached(second).english, "Central bank lowers rates");
        QTRY_COMPARE(NewsHeadlineService::cached(second).simplified, "央行下调利率");
        for (const auto& query : {"BANQUE", "lowers", "下调"}) {
            QVERIFY(news_search_matcher(query)(first));
            QVERIFY(news_search_matcher(query)(second));
            const auto matches = history(query, 1000);
            QVERIFY(matches.is_ok());
            QCOMPARE(matches.value().size(), 2);
            const QSet<QString> links{matches.value().at(0).link, matches.value().at(1).link};
            QCOMPARE(links, (QSet<QString>{first.link, second.link}));
            QCOMPARE(history(query, 1200).value().size(), 1);
        }

        first.headline = "Révision du communiqué";
        QVERIFY(repo_.upsert_batch({first}).is_ok());
        QVERIFY(!news_search_matcher("央行")(first));
        QVERIFY(history("央行", 1200).value().isEmpty());
        QCOMPARE(history("révision", 1200).value().size(), 1);
        QCOMPARE(history("央行", 1000, 1).value().first().id, second.id);
        QCOMPARE(calls, 4);
    }

    void bilingual_search_restores_the_same_story_offline_and_honours_revocation() {
        const auto restart = qEnvironmentVariable("NNL_TEST_SEARCH_RESTART");
        RSSFeed feed;
        feed.id = "user-wire";
        feed.url = "https://wire.example/rss";
        NewsArticle article;
        article.id = "policy";
        article.feed_id = feed.article_feed_id();
        article.source = "Washington";
        article.headline = "Fed holds rates steady";
        article.link = "https://wire.example/policy";
        article.summary = "Statement";
        article.tickers = {"SPY"};
        constexpr qint64 day = 86400;
        constexpr qint64 now = 1800000000;
        article.sort_ts = now - 2 * day;
        int calls = 0;
        NewsHeadlineService service([&](QString, QString, auto reply) {
            ++calls;
            reply(true, "美联储维持利率不变", "en");
        });
        if (restart.isEmpty()) {
            QVERIFY(service.set_auto_translate(feed, true));
            QVERIFY(repo_.upsert_batch({article}).is_ok());
            service.request(article);
            QTRY_COMPARE(NewsHeadlineService::cached(article).simplified, "美联储维持利率不变");
            QCOMPARE(calls, 1);
        }
        for (const auto& query : {"Fed", "美联储", "Washington", "Statement", "SPY"}) {
            QVERIFY(news_search_matcher(query)(article));
            for (const auto days : {7, 30}) {
                const auto result = history(query, now - days * day);
                QVERIFY(result.is_ok());
                QCOMPARE(result.value().size(), 1);
                const auto& row = result.value().first();
                QCOMPARE(row.id, article.id);
                QCOMPARE(row.link, article.link);
                QCOMPARE(row.headline, article.headline);
                QCOMPARE(row.source, article.source);
            }
            QVERIFY(history(query, now - day).value().isEmpty());
        }
        if (restart.isEmpty()) {
            QCOMPARE(calls, 1);
            QProcess child;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("NNL_TEST_SEARCH_RESTART", tmp_.path());
            child.setProcessEnvironment(env);
            child.setProcessChannelMode(QProcess::MergedChannels);
            child.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(QTest::currentTestFunction())});
            QVERIFY(child.waitForFinished());
            QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, child.readAll().constData());
            return;
        }
        auto active_search = news_search_matcher("美联储");
        QVERIFY(active_search(article));
        QVERIFY(service.set_auto_translate(feed, false));
        QVERIFY(!active_search(article));
        QVERIFY(!news_search_matcher("美联储")(article));
        QVERIFY(history("美联储").value().isEmpty());
        QCOMPARE(history("Fed").value().size(), 1);
        QCOMPARE(calls, 0);
    }
};

QTEST_GUILESS_MAIN(TestNewsSearch)
#include "tst_news_search.moc"
