#include "screens/news/NewsDetailText.h"
#include "services/news/NewsService.h"

#include <QLabel>
#include <QPushButton>
#include <QtTest>

using fincept::screens::NewsDetailText;
using fincept::services::NewsArticle;

class TestNewsDetailText : public QObject {
    Q_OBJECT
  private slots:
    void only_the_visible_story_text_is_sent_on_click() {
        NewsArticle article;
        article.headline = "Private headline";
        article.summary = "Rates up 1%";
        article.link = "https://example.org/private";
        article.feed_id = "private";
        QStringList requests;
        NewsDetailText view([&](QString text, QString target, auto reply) {
            requests << text << target;
            reply(true, "利率上涨 1%", "en");
        }, [] { return QStringLiteral("zh-CN"); });
        view.show();
        view.set_article(article);
        auto* button = view.findChild<QPushButton*>();
        auto* label = view.findChild<QLabel*>();
        QVERIFY(button && label);
        QCOMPARE(label->text(), article.summary);
        QVERIFY(requests.isEmpty());
        button->click();
        QCOMPARE(requests, QStringList({"Rates up 1%", "zh-CN"}));
        QCOMPARE(label->text(), QStringLiteral("利率上涨 1%"));
        button->click();
        QCOMPARE(label->text(), article.summary);
        QCOMPARE(requests.size(), 2);
    }

    void previous_readings_cannot_replace_or_reenable_the_current_one() {
        QList<NewsDetailText::Reply> replies;
        QStringList requests;
        NewsDetailText view([&](QString text, QString, auto reply) {
            requests << text;
            replies << reply;
        }, [] { return QStringLiteral("en"); });
        view.show();
        auto* button = view.findChild<QPushButton*>();
        auto* label = view.findChild<QLabel*>();
        NewsArticle story;
        story.headline = "Old";
        story.summary = "First";
        view.set_article(story);
        button->click();
        story.headline = "New";
        story.detail_text = "Summary\n\nBody";
        view.set_article(story);
        QCOMPARE(label->text(), story.detail_text);
        button->click();
        QCOMPARE(requests, QStringList({"First", "Summary\n\nBody"}));
        view.close();
        view.show();
        QCOMPARE(label->text(), story.detail_text);
        QVERIFY(button->isEnabled());
        button->click();
        QCOMPARE(replies.size(), 3);
        replies.at(1)(true, "Old reading", {});
        QVERIFY(!button->isEnabled());
        QCOMPARE(label->text(), story.detail_text);
        replies.at(2)(true, "Current reading", {});
        replies.at(0)(true, "Old story", {});
        QCOMPARE(label->text(), QStringLiteral("Current reading"));
        view.set_article(story);
        QCOMPARE(label->text(), story.detail_text);
    }

    void timeout_failure_and_late_results_allow_a_clean_retry() {
        QList<NewsDetailText::Reply> replies;
        NewsDetailText view([&](QString, QString, auto reply) { replies << reply; },
                            [] { return QStringLiteral("zh-CN"); }, nullptr, 100);
        view.show();
        auto* button = view.findChild<QPushButton*>();
        auto* label = view.findChild<QLabel*>();
        NewsArticle story;
        story.headline = "Not a summary";
        view.set_article(story);
        QVERIFY(!button->isEnabled());
        button->click();
        QVERIFY(replies.isEmpty());
        story.summary = "Ready";
        view.set_article(story);
        button->click();
        QTRY_VERIFY(button->isEnabled());
        QVERIFY(button->text().contains("RETRY"));
        QCOMPARE(label->text(), story.summary);
        button->click();
        QCOMPARE(replies.size(), 2);
        replies[0](true, "Too late", {});
        QVERIFY(!button->isEnabled());
        replies[1](false, "Error response", {});
        QCOMPARE(label->text(), story.summary);
        QVERIFY(button->text().contains("RETRY"));
        button->click();
        QCOMPARE(replies.size(), 3);
        replies[2](true, "<b>Ready</b>", {});
        QCOMPARE(label->text(), QStringLiteral("<b>Ready</b>"));
        QCOMPARE(label->textFormat(), Qt::PlainText);
    }

    void long_body_is_atomic_and_stops_sending_when_closed() {
        QStringList parts;
        QList<NewsDetailText::Reply> replies;
        NewsDetailText view([&](QString text, QString, auto reply) {
            parts << text;
            replies << reply;
        }, [] { return QStringLiteral("zh-CN"); });
        view.show();
        auto* button = view.findChild<QPushButton*>();
        auto* label = view.findChild<QLabel*>();
        NewsArticle story;
        story.headline = "A headline";
        story.detail_text = QStringLiteral("Summary\n\n") + QStringLiteral("More news. ").repeated(2500);
        view.set_article(story);
        button->click();
        QCOMPARE(parts.size(), 1);
        QVERIFY(parts.first().size() <= 4000);
        auto next = replies.takeFirst();
        next(true, "开头", {});
        QCOMPARE(label->text(), story.detail_text);
        QCOMPARE(replies.size(), 1);
        view.close();
        next = replies.takeFirst();
        next(true, "中间", {});
        QVERIFY(replies.isEmpty());
        view.show();
        parts.clear();
        button->click();
        while (!replies.isEmpty() && parts.size() < 10) {
            next = replies.takeFirst();
            next(true, "译文", {});
        }
        QCOMPARE(parts.join(QString()), story.detail_text);
        QVERIFY(label->text().startsWith("译文"));
        button->click();
        QCOMPARE(label->text(), story.detail_text);
    }
};

QTEST_MAIN(TestNewsDetailText)
#include "tst_news_detail_text.moc"
