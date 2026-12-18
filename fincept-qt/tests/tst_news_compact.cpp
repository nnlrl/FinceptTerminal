#include "core/config/AppSettings.h"
#include "screens/news/NewsFeedDelegate.h"
#include "screens/news/NewsFeedModel.h"
#include "screens/news/NewsSidePanel.h"
#include "screens/news/NewsTickerStrip.h"
#include "services/news/NewsHeadlineService.h"
#include "ui/theme/StyleSheets.h"
#include "ui/theme/ThemeManager.h"

#include <QListView>
#include <QTemporaryDir>
#include <QToolTip>
#include <QtTest>

using namespace fincept;
using namespace fincept::screens;
using namespace fincept::services;

// The app binds the singleton to Google in NewsNlpService.cpp. Use the same
// service with a controlled transport, without linking the network or account stack.
static QMap<QString, NewsHeadlineService::Reply> pending;
namespace fincept::services {
NewsHeadlineService& NewsHeadlineService::instance() {
    static NewsHeadlineService service(
        [](const QString& text, const QString& target, auto reply) { pending[text + target] = reply; });
    return service;
}
// Static display helpers normally linked with the RSS catalog and predictions service.
QString priority_string(Priority) {
    return "FLASH";
}
QString priority_color(Priority) {
    return "#ffaa00";
}
QString threat_level_color(ThreatLevel) {
    return "#ffaa00";
}
QString threat_level_string(ThreatLevel) {
    return "INFO";
}
QString sentiment_string(Sentiment) {
    return "NEUTRAL";
}
QString impact_string(Impact) {
    return "LOW";
}
QString relative_time(int64_t) {
    return "1m";
}
QString NewsCorrelationService::predictions_source_label() {
    return "Example";
}
} // namespace fincept::services

class TestNewsCompact : public QObject {
    Q_OBJECT
    QTemporaryDir settings;
    const QString en = QStringLiteral("Fed holds rates unchanged as AAPL & MSFT shares rise 10% after the meeting");
    const QString zh = QStringLiteral("美联储维持利率不变，AAPL 和 MSFT 在会议后上涨 10%");
  private slots:
    void initTestCase() {
        QVERIFY(settings.isValid());
        app_settings::use_store_under(settings.path());
        ui::ThemeManager::instance().apply_appearance("Dark", "Menlo", 14, "Default");
    }

    void cluster_translates_only_when_painted() {
        NewsCluster c;
        auto& a = c.lead_article;
        a.id = "lead";
        a.public_feed = true;
        a.feed_id = "test";
        a.headline = en;
        a.source = "WIRE";
        c.is_breaking = true;
        NewsFeedModel model;
        model.set_view_mode("CLUSTERS");
        model.set_clusters({c});
        NewsFeedDelegate delegate;
        QListView view;
        view.setModel(&model);
        view.setItemDelegate(&delegate);
        view.resize(270, 220);
        QVERIFY(pending.isEmpty());
        view.show();
        auto idx = model.index(0);
        QCOMPARE(idx.data().toString(), en);
        QTRY_VERIFY(pending.contains(en + "zh-CN"));
        QSignalSpy update(&model, &QAbstractItemModel::dataChanged);
        pending.take(en + "zh-CN")(true, zh, "en");
        QCOMPARE(idx.data().toString(), en + "\n" + zh);
        QVERIFY(!update.isEmpty());
        QVERIFY(idx.data(Qt::ToolTipRole).toString().contains(zh));
        QCOMPARE(model.article_at(0).headline, en);
    }

    void narrow_drawer_updates_top_stories_and_bookmarks_on_consent() {
        RSSFeed feed;
        feed.id = "usr-1";
        feed.url = "https://example.test/rss";
        NewsArticle a;
        a.id = "drawer";
        a.headline = zh;
        a.lang = "zh";
        a.source = "Wire";
        a.feed_id = feed.article_feed_id();
        a.link = "https://example.test/story";
        auto& service = NewsHeadlineService::instance();
        NewsSidePanel panel;
        panel.setStyleSheet(ui::styles::news_screen_styles());
        panel.resize(220, 580);
        panel.update_top_stories({a});
        panel.update_saved({a});
        panel.set_drawer_open(true);
        QSignalSpy clicked(&panel, &NewsSidePanel::article_clicked);
        auto rows = panel.findChildren<QPushButton*>();
        rows.removeIf([this](const auto* button) { return !button->toolTip().contains(zh); });
        QCOMPARE(rows.size(), 2);
        QTRY_VERIFY(rows[0]->isVisible());
        panel.grab();
        QVERIFY(!pending.contains(zh + "en"));
        QVERIFY(service.set_auto_translate(feed, true));
        QTRY_VERIFY(pending.contains(zh + "en"));
        pending.take(zh + "en")(true, en, "zh-CN");
        for (auto* btn : rows) {
            const auto lines = btn->text().split('\n');
            QCOMPARE(lines.size(), 2);
            QVERIFY(lines[0].contains("Fed"));
            QVERIFY(lines[1].contains("美联储"));
            QVERIFY(lines[0].endsWith(QChar(0x2026)));
            QVERIFY(lines[1].endsWith(QChar(0x2026)));
            QVERIFY(btn->toolTip().contains(en.toHtmlEscaped()));
            QVERIFY(btn->toolTip().contains(zh));
            QVERIFY(btn->height() >= 2 * btn->fontMetrics().height());
            QTest::mouseClick(btn, Qt::LeftButton);
            QCOMPARE(clicked.size(), 1);
            QCOMPARE(clicked.takeFirst().first().value<NewsArticle>().link, a.link);
        }
        ui::ThemeManager::instance().apply_appearance("Light", "Menlo", 24, "Default");
        panel.setStyleSheet(ui::styles::news_screen_styles());
        QCoreApplication::processEvents();
        for (auto* btn : rows) {
            QVERIFY(btn->height() >= 2 * btn->fontMetrics().height());
            QVERIFY(btn->mapTo(&panel, btn->rect().topRight()).x() < panel.width());
        }
        QVERIFY(service.set_auto_translate(feed, false));
        for (auto* btn : rows) {
            QVERIFY(!btn->toolTip().contains("Fed"));
            QVERIFY(!btn->text().contains("Fed"));
        }
    }

    void ticker_pairs_third_language_and_rejects_stale_replies() {
        ui::ThemeManager::instance().apply_appearance("Light", "Menlo", 24, "Default");
        const auto fr = QStringLiteral("La Fed maintient les taux et les actions AAPL et MSFT montent de 10 %");
        NewsArticle a;
        a.priority = Priority::FLASH;
        a.id = "ticker";
        a.feed_id = "alert";
        a.public_feed = true;
        a.lang = "fr";
        a.headline = fr;
        a.source = "Wire";
        a.link = "https://example.test/ticker";
        NewsTickerStrip bar;
        bar.setStyleSheet(ui::styles::news_screen_styles());
        bar.resize(420, 40);
        bar.set_articles({a});
        bar.show();
        bar.pause();
        QSignalSpy clicked(&bar, &NewsTickerStrip::article_clicked);
        QTRY_VERIFY(pending.contains(fr + "en"));
        QTRY_VERIFY(pending.contains(fr + "zh-CN"));
        pending.take(fr + "zh-CN")(true, zh, "fr");
        pending.take(fr + "en")(true, en, "fr");
        auto hover = [&] {
            const QPoint pos(15, bar.height() / 2);
            QHelpEvent event(QEvent::ToolTip, pos, bar.mapToGlobal(pos));
            QApplication::sendEvent(&bar, &event);
            return QToolTip::text();
        };
        auto full = hover();
        QVERIFY(full.contains(fr));
        QVERIFY(full.contains(zh));
        QVERIFY(full.contains(en.toHtmlEscaped()));
        QVERIFY(full.indexOf(zh) > full.indexOf(en.toHtmlEscaped()));
        QTest::mouseClick(&bar, Qt::LeftButton, {}, QPoint(210, bar.height() - 6));
        QCOMPARE(clicked.size(), 1);
        QCOMPARE(clicked.takeFirst().first().value<NewsArticle>().link, a.link);

        a.headline = "First pending headline";
        a.lang = "en";
        bar.set_articles({a});
        QTRY_VERIFY(pending.contains(a.headline + "zh-CN"));
        auto reply = pending.take(a.headline + "zh-CN");
        a.headline = "New headline after refresh";
        bar.set_articles({a});
        reply(true, "过期译文", "en");
        QTRY_VERIFY(pending.contains(a.headline + "zh-CN"));
        pending.take(a.headline + "zh-CN")(false, {}, {});
        full = hover();
        QVERIFY(full.contains(a.headline));
        QVERIFY(!full.contains("过期译文"));
        QTest::mouseClick(&bar, Qt::LeftButton, {}, QPoint(15, bar.height() / 2));
        QCOMPARE(clicked.size(), 1);
        QCOMPARE(clicked.takeFirst().first().value<NewsArticle>().headline, a.headline);
    }

    void ticker_keeps_scrolling_after_one_translation_fails() {
        ui::ThemeManager::instance().apply_appearance("Dark", "Menlo", 14, "Default");
        NewsArticle a;
        a.priority = Priority::FLASH;
        a.source = "Wire";
        a.lang = "en";
        a.feed_id = "scroll";
        a.id = "first";
        a.public_feed = true;
        a.headline = "Stocks gain";
        a.sort_ts = 100;
        auto b = a;
        b.id = "second";
        b.sort_ts = 95;
        b.headline = "Bank cuts rates";
        NewsTickerStrip bar;
        bar.resize(780, 40);
        bar.set_articles({b, a});
        bar.show();
        QTRY_VERIFY(pending.contains(a.headline + "zh-CN") && pending.contains(b.headline + "zh-CN"));
        pending.take(a.headline + "zh-CN")(false, {}, {});
        pending.take(b.headline + "zh-CN")(true, "银行降息", "en");
        // The strip deliberately pauses while reading under the pointer.
        QCoreApplication::processEvents();
        QEnterEvent enter(QPoint(45, 10), QPoint(45, 10), bar.mapToGlobal(QPoint(45, 10)));
        QApplication::sendEvent(&bar, &enter);
        const auto before = bar.grab().toImage();
        QTest::qWait(120);
        QCOMPARE(bar.grab().toImage(), before);
        QEvent leave(QEvent::Leave);
        QApplication::sendEvent(&bar, &leave);
        QTRY_VERIFY_WITH_TIMEOUT(bar.grab().toImage() != before, 700);
        bar.pause();
        QSignalSpy clicked(&bar, &NewsTickerStrip::article_clicked);
        QSet<QString> clicked_ids;
        for (int x = 4; x < bar.width(); x += 25) {
            const QPoint pos(x, bar.height() / 2);
            QTest::mouseClick(&bar, Qt::LeftButton, {}, pos);
            if (clicked.isEmpty())
                continue;
            const auto article = clicked.takeFirst().first().value<NewsArticle>();
            clicked_ids << article.id;
            QHelpEvent event(QEvent::ToolTip, pos, bar.mapToGlobal(pos));
            QApplication::sendEvent(&bar, &event);
            QVERIFY(QToolTip::text().contains(article.headline));
            QCOMPARE(QToolTip::text().contains("银行降息"), article.id == b.id);
            if (clicked_ids.size() == 2)
                break;
        }
        QCOMPARE(clicked_ids.size(), 2);
    }
};
QTEST_MAIN(TestNewsCompact)
#include "tst_news_compact.moc"
