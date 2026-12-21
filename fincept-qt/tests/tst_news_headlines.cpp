#include "core/config/AppSettings.h"
#include "services/news/NewsHeadlineService.h"
#include "services/news/NewsService.h"

#include "storage/sqlite/CacheDatabase.h"

#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <future>

using namespace fincept::services;

class TestNewsHeadlines : public QObject {
    Q_OBJECT

    QTemporaryDir settings_;

  private slots:
    void initTestCase() {
        QVERIFY(settings_.isValid());
        fincept::app_settings::use_store_under(qEnvironmentVariable("NNL_TEST_RSS_RESTART", settings_.path()));
    }

    void custom_sources_require_independent_consent_even_for_identical_titles() {
        RSSFeed first;
        first.id = "usr-one";
        first.url = "https://user:secret@private.example/rss?token=123";
        RSSFeed second = first;
        second.id = "usr-two";
        NewsArticle article;
        article.headline = "Fed holds rates steady";
        article.source = "Wire";
        article.summary = "Confidential summary";
        article.link = first.url;
        article.feed_id = first.article_feed_id();
        auto other = article;
        other.feed_id = second.article_feed_id();
        QStringList requests;
        NewsHeadlineService service([&](QString text, QString target, auto reply) {
            requests << text << target;
            reply(true, "美联储维持利率不变", "en");
        });

        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        QCOMPARE(service.request(other).lines(), QStringList{article.headline});
        QVERIFY(requests.isEmpty());
        QVERIFY(service.set_auto_translate(first, true));
        QCOMPARE(service.request(article).simplified, "美联储维持利率不变");
        QCOMPARE(service.request(other).lines(), QStringList{article.headline});
        QCOMPARE(requests, (QStringList{"Fed holds rates steady", "zh-CN"}));
        QVERIFY(service.set_auto_translate(first, false));
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
        article.headline = "Fed cuts rates";
        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        QCOMPARE(requests.size(), 2);
    }

    void revocation_discards_queued_work_and_late_language_corrections() {
        RSSFeed feed;
        feed.id = "usr-revoked";
        feed.url = "https://private.example/rss";
        NewsArticle article;
        article.feed_id = feed.article_feed_id();
        article.headline = "美联储维持利率不变";
        QStringList requests;
        QList<NewsHeadlineService::Reply> replies;
        NewsHeadlineService service([&](QString text, QString target, auto reply) {
            requests << text << target;
            replies << reply;
        });
        QVERIFY(service.set_auto_translate(feed, true));
        service.request(article);
        QCOMPARE(requests, (QStringList{article.headline, "en"}));
        service.pause_requests(100);
        auto queued = article;
        queued.headline = "Private news from yesterday";
        service.request(queued);
        QVERIFY(service.set_auto_translate(feed, false));
        QVERIFY(service.set_auto_translate(feed, true)); // a new grant must not revive the previous queue
        replies.takeFirst()(true, "Fed holds rates steady", "zh-TW");
        QTest::qWait(200);
        QCOMPARE(requests, (QStringList{article.headline, "en"}));
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
        service.request(article);
        QCOMPARE(replies.size(), 1);
        QVERIFY(service.set_auto_translate(feed, false));
        replies.takeFirst()(true, "Fed holds rates steady", "zh-TW");
        QCOMPARE(requests.size(), 4);
        QVERIFY(service.set_auto_translate(feed, true));
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
    }

    void restart_keeps_local_consent_and_worker_cache_isolation() {
        RSSFeed feed;
        feed.id = "usr-restart";
        feed.url = "https://private.example/a";
        auto other = feed;
        other.id = "usr-other";
        auto replacement = feed;
        replacement.url = "https://private.example/b";
        NewsArticle article;
        article.feed_id = feed.article_feed_id();
        article.headline = "Fed holds rates steady";
        auto& db = fincept::CacheDatabase::instance();
        const auto close = qScopeGuard([&] { db.close(); });
        const auto restart = qEnvironmentVariable("NNL_TEST_RSS_RESTART");
        if (restart.isEmpty()) {
            QVERIFY(db.open(settings_.filePath("cache.db")).is_ok());
            NewsHeadlineService service([](QString, QString, auto reply) {
                reply(true, "美联储维持利率不变", "en");
            });
            QVERIFY(service.set_auto_translate(feed, true));
            service.request(article);
            QTRY_COMPARE(NewsHeadlineService::cached(article).simplified, "美联储维持利率不变");
            db.close();
            QProcess child;
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("NNL_TEST_RSS_RESTART", settings_.path());
            child.setProcessEnvironment(env);
            child.setProcessChannelMode(QProcess::MergedChannels);
            child.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(QTest::currentTestFunction())});
            QVERIFY(child.waitForFinished());
            QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, child.readAll().constData());
            return;
        }

        QVERIFY(db.open(restart + "/cache.db").is_ok());
        NewsHeadlineService offline([](QString, QString, auto) { QFAIL("unexpected automatic request"); });
        QVERIFY(offline.auto_translate(feed));
        QVERIFY(!offline.auto_translate(other));
        QVERIFY(!offline.auto_translate(replacement));
        auto worker_read = [&] {
            return std::async(std::launch::async, [&] { return NewsHeadlineService::cached(article); }).get();
        };
        QCOMPARE(worker_read().simplified, "美联储维持利率不变");
        QTRY_COMPARE(offline.request(article).simplified, "美联储维持利率不变");
        QVERIFY(offline.set_auto_translate(feed, false));
        QCOMPARE(worker_read().lines(), QStringList{article.headline});
        QCOMPARE(offline.request(article).lines(), QStringList{article.headline});
    }

    void offline_restart_keeps_targets_separate_and_respects_title_revisions() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto& db = fincept::CacheDatabase::instance();
        const auto path = dir.filePath("cache.db");
        QVERIFY(db.open(path).is_ok());
        NewsArticle article;
        article.public_feed = true;
        article.feed_id = "wire";
        article.id = "unchanged";
        article.headline = "La banque centrale baisse les taux";
        {
            NewsHeadlineService online([](QString, QString target, auto reply) {
                reply(true, target == "en" ? "Central bank cuts rates" : "央行下调利率", "fr");
            });
            online.request(article);
            QTRY_COMPARE(NewsHeadlineService::cached(article).simplified, "央行下调利率");
            QTRY_COMPARE(NewsHeadlineService::cached(article).english, "Central bank cuts rates");
            NewsArticle partial = article;
            partial.headline = "聯準會維持利率不變";
            NewsHeadlineService interrupted([](QString, QString target, auto reply) {
                if (target == "en")
                    reply(true, "Fed holds rates steady", "zh-TW");
            });
            interrupted.request(partial);
            QTRY_COMPARE(NewsHeadlineService::cached(partial).english, "Fed holds rates steady");
        }
        db.close();
        QVERIFY(db.open(path).is_ok());
        const auto close = qScopeGuard([&] { db.close(); });
        NewsHeadlineService offline([](QString, QString, auto) { QFAIL("unexpected automatic request"); });
        const QStringList expected{"Central bank cuts rates", "央行下调利率"};
        QCOMPARE(NewsHeadlineService::cached(article).lines(), expected);
        QTRY_COMPARE(offline.request(article).lines(), expected);
        QCOMPARE(offline.request(article).lines(), expected);
        auto partial = article;
        partial.headline = "聯準會維持利率不變";
        QCOMPARE(NewsHeadlineService::cached(partial).lines(), (QStringList{"Fed holds rates steady", partial.headline}));
        NewsHeadlineService restored([](QString, QString target, auto reply) {
            QCOMPARE(target, "zh-CN");
            reply(true, "美联储维持利率不变", "zh-TW");
        });
        QTRY_COMPARE(restored.request(partial).lines(), (QStringList{"Fed holds rates steady", "美联储维持利率不变"}));
        article.feed_id = "second";
        QCOMPARE(offline.lookup(article).lines(), QStringList{article.headline});
        article.feed_id = "wire";
        article.public_feed = false;
        QCOMPARE(offline.request(article).lines(), QStringList{article.headline});
        article.public_feed = true;
        article.headline += " !";
        QCOMPARE(offline.lookup(article).lines(), QStringList{article.headline});
    }

    void locked_cache_does_not_block_readers_or_hide_the_new_translation() {
        QTemporaryDir dir;
        auto& db = fincept::CacheDatabase::instance();
        QVERIFY(db.open(dir.filePath("locked.db")).is_ok());
        const auto close = qScopeGuard([&] { db.close(); });
        auto lock = QSqlDatabase::addDatabase("QSQLITE", "other-writer");
        lock.setDatabaseName(db.path());
        QVERIFY(lock.open());
        QSqlQuery tx(lock);
        QVERIFY(tx.exec("BEGIN IMMEDIATE"));
        NewsArticle article;
        article.public_feed = true;
        article.feed_id = "public";
        article.headline = "Markets rally";
        NewsHeadlineService service([](QString, QString, auto reply) { reply(true, "市场上涨", "en"); });
        QElapsedTimer elapsed;
        elapsed.start();
        service.request(article);
        QTRY_COMPARE_WITH_TIMEOUT(service.lookup(article).simplified, "市场上涨", 1500);
        QVERIFY(elapsed.elapsed() < 1500);
        QVERIFY(NewsHeadlineService::cached_matcher("上涨", service.pending_writes())(article));
        QVERIFY(tx.exec("COMMIT"));
        QTRY_COMPARE(NewsHeadlineService::cached(article).simplified, "市场上涨");
    }

    void latest_visible_title_jumps_the_backlog_and_shares_inflight_work() {
        NewsArticle article;
        article.feed_id = "wire";
        article.public_feed = true;
        QStringList requests;
        QList<NewsHeadlineService::Reply> replies;
        NewsHeadlineService service([&](QString text, QString, auto reply) {
            requests << text;
            replies << reply;
        });
        for (int i = 0; i < 20; ++i) {
            article.headline = QStringLiteral("Fed holds rates steady %1").arg(i);
            QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        }
        QVERIFY(!requests.isEmpty() && requests.size() < 20);
        article.headline = "Fed holds rates steady 10"; // visible again in the detail view
        service.request(article);
        replies.takeFirst()(true, "美联储维持利率不变", "en");
        QCOMPARE(requests.last(), article.headline);
        service.request(article);
        while (!replies.isEmpty())
            replies.takeFirst()(true, "美联储维持利率不变", "en");
        QCOMPARE(requests.count(article.headline), 1);
        QCOMPARE(service.lookup(article).simplified, "美联储维持利率不变");
    }

    void disconnected_target_recovers_without_repeating_the_other_language() {
        NewsArticle article;
        article.feed_id = "wire";
        article.public_feed = true;
        article.headline = "La banque centrale baisse les taux";
        bool connected = false;
        QStringList targets;
        NewsHeadlineService service([&](QString, QString target, auto reply) {
            targets << target;
            if (target == "en")
                reply(true, "Central bank cuts rates", "fr");
            else
                reply(connected, connected ? "央行下调利率" : "", "fr");
        });
        const QStringList partial{"Central bank cuts rates", article.headline};
        QCOMPARE(service.request(article).lines(), partial);
        QCOMPARE(service.request(article).lines(), partial); // repaint during backoff
        QCOMPARE(targets.count("zh-CN"), 1);
        connected = true;
        QTRY_COMPARE_WITH_TIMEOUT(service.lookup(article).simplified, "央行下调利率", 2500);
        QCOMPARE(targets.count("en"), 1);
        QCOMPARE(targets.count("zh-CN"), 2);
        QCOMPARE(service.lookup(article).original, article.headline);
    }

    void rate_limit_defers_other_titles_but_not_reading() {
        NewsArticle article;
        article.feed_id = "wire";
        article.public_feed = true;
        article.headline = "Fed holds rates steady";
        QStringList requests;
        NewsHeadlineService::Reply first;
        NewsHeadlineService service([&](QString text, QString, auto reply) {
            requests << text;
            if (requests.size() == 1)
                first = reply;
            else
                reply(true, "利率下调", "en");
        });
        service.request(article);
        service.pause_requests(250); // equivalent of HTTP 429 with Retry-After
        first(false, {}, {});
        article.headline = "Fed cuts rates";
        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        QTest::qWait(50);
        QCOMPARE(requests.size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(service.lookup(article).simplified, "利率下调", 1500);
        QCOMPARE(requests.at(1), article.headline);
    }

    void offline_headlines_cache_the_pair() {
        NewsArticle article;
        article.feed_id = "korea-times";
        article.public_feed = true;
        article.lang = "en";
        article.headline = "P&G Korea pivots to bet on people in AI era";
        article.summary = "Not part of the automatic request";
        int local = 0;
        NewsHeadlineService service([&](QString title, QString target, auto reply) {
            QCOMPARE(title, article.headline);
            QCOMPARE(target, "zh-CN");
            ++local;
            reply(true, "宝洁韩国公司在人工智能时代转向人才投资", {});
        });
        service.request(article);
        QCOMPARE(service.lookup(article).lines(),
                 (QStringList{article.headline, "宝洁韩国公司在人工智能时代转向人才投资"}));
        service.request(article);
        QCOMPARE(local, 1);
    }

    void offline_failure_keeps_original_and_revocation_discards_late_success() {
        RSSFeed feed;
        feed.id = "custom-local";
        feed.url = "https://example.org/finance";
        NewsArticle a;
        a.feed_id = feed.article_feed_id();
        a.headline = "Fed holds rates steady";
        NewsHeadlineService::Reply pending;
        NewsHeadlineService service([&](QString, QString, auto cb) { pending = cb; });
        service.request(a);
        QVERIFY(!pending);
        QVERIFY(service.set_auto_translate(feed, true));
        service.request(a);
        QVERIFY(pending);
        QVERIFY(service.set_auto_translate(feed, false));
        pending(true, "美联储维持利率不变", {});
        pending = {};
        QVERIFY(service.set_auto_translate(feed, true));
        QCOMPARE(service.lookup(a).lines(), QStringList{a.headline});
        service.request(a);
        QVERIFY(pending);
        pending(false, {}, {});
        QCOMPARE(service.lookup(a).lines(), QStringList{a.headline});
        QVERIFY(service.set_auto_translate(feed, false));
    }

    void late_timeout_reply_cannot_replace_a_retry_or_a_revision() {
        NewsArticle article;
        article.feed_id = "wire";
        article.public_feed = true;
        article.headline = "Fed holds rates steady";
        QList<NewsHeadlineService::Reply> replies;
        NewsHeadlineService service([&](QString, QString, auto reply) { replies << reply; }, 300);
        service.request(article);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 2, 2000);
        replies.first()(true, "迟到的旧译文", "en");
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
        replies.last()(true, "美联储维持利率不变", "en");
        QCOMPARE(service.lookup(article).simplified, "美联储维持利率不变");
        article.headline = "Fed cuts rates";
        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        replies.first()(true, "迟到的旧译文", "en");
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
    }

    void public_headline_only() {
        NewsArticle article;
        article.id = "wire-1";
        article.headline = "Fed holds rates steady";
        article.summary = "Do not send this summary";
        article.link = "https://private.example/?key=hidden";
        article.feed_id = "wire";
        article.public_feed = true;
        QStringList requests;
        NewsHeadlineService::Reply answer;
        NewsHeadlineService service([&](QString text, QString target, auto reply) {
            requests << target << text;
            answer = reply;
        });
        QCOMPARE(service.request(article).lines(), QStringList{"Fed holds rates steady"});
        QCOMPARE(requests, (QStringList{"zh-CN", "Fed holds rates steady"}));
        answer(true, "美联储维持利率不变", "en");
        QCOMPARE(service.lookup(article).lines(), (QStringList{"Fed holds rates steady", "美联储维持利率不变"}));
        QCOMPARE(article.id, "wire-1");
        QCOMPARE(article.headline, "Fed holds rates steady");
    }

    void unverified_feed_never_sends_or_reuses_a_public_translation() {
        NewsArticle article;
        article.headline = "Fed holds rates steady";
        article.source = "Wire";
        article.feed_id = "wire";
        QStringList requests;
        NewsHeadlineService service([&](QString text, QString, auto reply) {
            requests << text;
            reply(true, "美联储维持利率不变", "en");
        });
        article.public_feed = true;
        QCOMPARE(service.request(article).lines().size(), 2);
        article.public_feed = false; // custom URL overlay on the same catalogue id
        QCOMPARE(service.lookup(article).lines(), QStringList{article.headline});
        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        article.feed_id.clear(); // old cached row
        QCOMPARE(service.request(article).lines(), QStringList{article.headline});
        QCOMPARE(requests, QStringList{article.headline});
    }

    void pair_by_headline_language_data() {
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("english");
        QTest::addColumn<QString>("chinese");
        QTest::addColumn<QStringList>("targets");
        QTest::newRow("zh") << "央行下调利率" << "Central bank cuts rates" << "央行下调利率" << QStringList{"en"};
        QTest::newRow("mixed") << "AAPL 股价上涨" << "AAPL shares rise" << "AAPL 股价上涨" << QStringList{"en"};
        QTest::newRow("fr") << "La banque centrale baisse les taux" << "Central bank cuts rates"
                           << "央行下调利率" << QStringList{"en", "zh-CN"};
    }

    void pair_by_headline_language() {
        QFETCH(QString, original);
        QFETCH(QString, english);
        QFETCH(QString, chinese);
        QFETCH(QStringList, targets);
        NewsArticle article;
        article.headline = original;
        article.lang = "en"; // e.g. a long English summary, unrelated to the title
        article.public_feed = true;
        article.feed_id = "wire";
        QMap<QString, NewsHeadlineService::Reply> pending;
        NewsHeadlineService service([&](QString text, QString target, auto reply) {
            QCOMPARE(text, original);
            pending.insert(target, reply);
        });
        QCOMPARE(service.request(article).lines(), QStringList{original});
        QCOMPARE(pending.keys(), targets);
        if (pending.contains("zh-CN"))
            pending["zh-CN"](true, chinese, "fr");
        pending["en"](true, english, targets.size() == 2 ? "fr" : "zh-CN");
        QCOMPARE(service.lookup(article).lines(), (QStringList{english, chinese}));
        QCOMPARE(service.lookup(article).original, original);
    }

    void partial_or_failed_reply_keeps_original() {
        NewsArticle article;
        article.public_feed = true;
        article.feed_id = "wire";
        article.headline = "La banque centrale baisse les taux";
        NewsHeadlineService service([](QString text, QString target, auto reply) {
            if (target == "en")
                reply(true, "Central bank cuts rates", "fr");
            else
                reply(true, text, "fr"); // unchanged text is not a translated headline
        });
        const auto title = service.request(article);
        QVERIFY(title.simplified.isEmpty());
        QCOMPARE(title.lines(), (QStringList{"Central bank cuts rates", article.headline}));
        QCOMPARE(title.lines(true), title.lines());
        NewsHeadlineService offline([](QString, QString, auto reply) { reply(false, {}, {}); });
        QCOMPARE(offline.request(article).lines(), QStringList{article.headline});
    }

    void traditional_headline_does_not_require_a_worker_language_tag() {
        NewsArticle article;
        article.public_feed = true;
        article.feed_id = "taiwan";
        article.headline = "聯準會維持利率不變";
#ifdef Q_OS_MACOS
        article.lang = "zh";
#else
        article.lang = "zh-TW";
#endif
        NewsHeadlineService service([](QString, QString target, auto reply) {
            reply(true, target == "en" ? "Fed holds rates steady" : "美联储维持利率不变", {});
        });
        QCOMPARE(service.request(article).lines(), (QStringList{"Fed holds rates steady", "美联储维持利率不变"}));
    }

    void translation_detection_corrects_a_weak_local_guess() {
        NewsArticle article;
        article.public_feed = true;
        article.feed_id = "wire";
        article.headline = "聯準會維持利率不變";
        article.lang = "zh";
        NewsHeadlineService service([](QString, QString target, auto reply) {
            reply(true, target == "en" ? "Fed holds rates steady" : "美联储维持利率不变", "zh-TW");
        });
        const auto title = service.request(article);
        QCOMPARE(title.lines(), (QStringList{"Fed holds rates steady", "美联储维持利率不变"}));
        QCOMPARE(title.lines(true), (QStringList{"Fed holds rates steady", "美联储维持利率不变", article.headline}));
    }
};

QTEST_GUILESS_MAIN(TestNewsHeadlines)
#include "tst_news_headlines.moc"
