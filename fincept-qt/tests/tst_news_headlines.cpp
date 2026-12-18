#include "services/news/NewsHeadlineService.h"
#include "services/news/NewsService.h"

#include <QTest>

using namespace fincept::services;

class TestNewsHeadlines : public QObject {
    Q_OBJECT

  private slots:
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
