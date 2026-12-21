#include "core/config/AppSettings.h"
#include "screens/news/NewsCommandBar.h"
#include "screens/news/NewsFeedDelegate.h"
#include "screens/news/NewsFeedModel.h"
#include "screens/news/NewsFeedPanel.h"
#include "screens/news/NewsSidePanel.h"
#include "screens/news/NewsTickerStrip.h"
#include "screens/news/dialogs/RssFeedEditDialog.h"
#include "services/news/NewsHeadlineService.h"
#include "services/news/RssFeedProbeService.h"
#include "storage/repositories/WatchlistRepository.h"
#include "ui/theme/StyleSheets.h"
#include "ui/theme/ThemeManager.h"

#include <QListView>
#include <QTemporaryDir>
#include <QToolTip>
#include <QtTest>

using namespace fincept;
using namespace fincept::screens;
using namespace fincept::services;

// The app binds the singleton to the local model in NewsNlpService.cpp. Use the same
// service with a controlled transport, without linking the network or account stack.
static QMap<QString, NewsHeadlineService::Reply> pending;
namespace fincept::services {
NewsHeadlineService& NewsHeadlineService::instance() {
    static NewsHeadlineService service(
        [](const QString& text, const QString& target, auto reply) { pending[text + target] = reply; });
    return service;
}
// Static display helpers normally linked with the RSS catalog and predictions service.
NewsService& NewsService::instance() {
    qFatal("Unexpected live feed lookup");
}
QVector<NewsService::EditorFeed> NewsService::list_all_feeds_for_editor() const {
    qFatal("Unexpected live feed lookup");
}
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

// The feed context menu must not touch persisted watchlists while rendering.
namespace fincept {
WatchlistRepository& WatchlistRepository::instance() {
    qFatal("Unexpected lookup");
}
Result<QVector<Watchlist>> WatchlistRepository::list_all() {
    qFatal("Unexpected lookup");
}
Result<QVector<WatchlistStock>> WatchlistRepository::get_stocks(const QString&) {
    qFatal("Unexpected lookup");
}
Result<void> WatchlistRepository::add_stock(const QString&, const QString&, const QString&, const QString&) {
    qFatal("Unexpected lookup");
}
} // namespace fincept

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

    void translated_filters_keep_machine_values() {
        NewsCommandBar bar;
        bar.setStyleSheet(ui::styles::news_screen_styles());
        bar.resize(780, bar.height());
        bar.set_active_variant("FINANCE");
        bar.set_active_region("EUROPE");
        bar.show();
        QSignalSpy category(&bar, &NewsCommandBar::category_changed);
        QSignalSpy variant(&bar, &NewsCommandBar::variant_changed);
        QSignalSpy region(&bar, &NewsCommandBar::region_filter_changed);
        QSignalSpy view(&bar, &NewsCommandBar::view_mode_changed);
        auto button = [&bar](const QString& text) -> QPushButton* {
            for (auto* b : bar.findChildren<QPushButton*>())
                if (b->text() == text)
                    return b;
            return nullptr;
        };
        QVERIFY(button("MKT"));
        button("MKT")->click();
        QCOMPARE(category.takeFirst().first().toString(), "MKT");
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_cn));
        QCoreApplication::processEvents();
        QVERIFY(button("市场"));
        QVERIFY(bar.width() <= 780);
        button("市场")->click();
        NewsSidePanel drawer;
        drawer.update_categories({{"MARKETS", 1}, {"OTHER", 2}});
        QSignalSpy picked(&drawer, &NewsSidePanel::category_clicked);
        for (auto* b : drawer.findChildren<QPushButton*>())
            if (b->text() == "市场")
                b->click();
        QCOMPARE(picked.size(), 1);
        QCOMPARE(picked.first().first().toString(), "MARKETS");
        QCOMPARE(category.takeFirst().first().toString(), "MKT");
        QVERIFY(button("聚合"));
        button("聚合")->click();
        QCOMPARE(view.takeFirst().first().toString(), "CLUSTERS");
        QVERIFY(variant.isEmpty() && region.isEmpty());
        for (auto* combo : bar.findChildren<QComboBox*>()) {
            if (combo->currentText() == "金融")
                combo->setCurrentText("宏观");
            if (combo->currentText() == "欧洲")
                combo->setCurrentText("日本");
        }
        QCOMPARE(variant.size(), 1);
        QCOMPARE(variant.first().first().toString(), "MACRO");
        QCOMPARE(region.size(), 1);
        QCOMPARE(region.first().first().toString(), "JAPAN");
        qApp->removeTranslator(&zh_cn);
        QCoreApplication::processEvents();
        QVERIFY(button("MKT"));
        QCOMPARE(variant.size(), 1);
        QCOMPARE(region.size(), 1);
    }

    void rss_editor_keeps_codes_and_custom_values() {
        RSSFeed feed;
        feed.id = "usr-watch";
        feed.category = "MARKETS";
        feed.region = "JAPAN";
        feed.name = "News Wire";
        feed.url = "https://example.test/rss.xml";
        RssFeedEditDialog editor(feed, false);
        editor.show();
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_cn));
        QCoreApplication::processEvents();
        QCOMPARE(editor.feed().category, "MARKETS");
        QCOMPARE(editor.feed().region, "JAPAN");
        for (auto* combo : editor.findChildren<QComboBox*>()) {
            if (combo->currentText() == "市场")
                combo->setCurrentText("财报");
            if (combo->currentText() == "日本")
                combo->setEditText("LOCAL");
        }
        QCOMPARE(editor.feed().category, "EARNINGS");
        QCOMPARE(editor.feed().region, "LOCAL");
        qApp->removeTranslator(&zh_cn);
        QCoreApplication::processEvents();
        QCOMPARE(editor.feed().category, "EARNINGS");
        QCOMPARE(editor.feed().region, "LOCAL");
        QCOMPARE(editor.feed().name, feed.name);
        QCOMPARE(editor.feed().url, feed.url);
    }

    void localized_article_metadata_leaves_the_story_intact() {
        NewsArticle article;
        article.id = "urgent";
        article.headline = "Fed hikes rates";
        article.region = "US";
        article.category = "ECONOMIC";
        article.event_type = "RATES";
        article.priority = Priority::FLASH;
        article.source = "Wire";
        article.sort_ts = 1750000000;
        article.link = "https://example.test/story";
        NewsCluster cluster;
        cluster.lead_article = article;
        NewsFeedModel model;
        model.set_wire_articles({article});
        model.set_clusters({cluster});
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        for (bool chinese : {false, true}) {
            if (chinese)
                QVERIFY(qApp->installTranslator(&zh_cn));
            for (const auto& mode : {"WIRE", "CLUSTERS"}) {
                model.set_view_mode(mode);
                const auto item = model.index(0);
                const auto tooltip = item.data(Qt::ToolTipRole).toString();
                QVERIFY(tooltip.contains(chinese ? "美国" : "US"));
                QVERIFY(tooltip.contains(chinese ? "利率" : "RATES"));
                QVERIFY(tooltip.contains(chinese ? "快讯" : "FLASH"));
                const auto original = item.data(ArticleRole).value<NewsArticle>();
                QCOMPARE(original.headline, article.headline);
                QCOMPARE(original.source, article.source);
                QCOMPARE(original.link, article.link);
                QCOMPARE(original.sort_ts, article.sort_ts);
            }
        }
    }

    void localized_probe_keeps_the_feed_title_and_item_count() {
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_cn));
        RssProbeResult result;
        result.verdict = RssProbeResult::Verdict::Feed;
        result.title = "MARKETS";
        result.item_count = 3;
        auto text = RssFeedProbeService::describe(result);
        QVERIFY(text.contains("MARKETS"));
        QVERIFY(text.contains("3 条内容"));
        result.verdict = RssProbeResult::Verdict::Html;
        QVERIFY(RssFeedProbeService::describe(result).contains("服务器返回了 HTML"));
    }

    void priority_filter_selections_and_empty_states() {
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_cn));
        NewsCommandBar bar;
        bar.setStyleSheet(ui::styles::news_screen_styles());
        bar.resize(1920, bar.height());
        bar.show();
        QComboBox* priority = nullptr;
        for (auto* combo : bar.findChildren<QComboBox*>())
            if (combo->currentText() == "全部优先级")
                priority = combo;
        QVERIFY(priority);
        QCOMPARE(priority->currentData().toString(), "ALL");
        QSignalSpy changed(&bar, &NewsCommandBar::priority_filter_changed);
        priority->setCurrentText("紧急");
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toString(), "URGENT");
        QCOMPARE(priority->currentData().toString(), "URGENT");
        NewsFeedPanel feed;
        feed.setStyleSheet(ui::styles::news_screen_styles());
        feed.resize(390, 480);
        feed.show();
        auto has_button = [&](const QString& label) {
            for (auto* b : feed.findChildren<QPushButton*>())
                if (b->isVisible() && b->text() == label)
                    return true;
            return false;
        };
        feed.set_empty_state(true, NewsFeedPanel::EmptyKind::Filtered);
        QTRY_VERIFY(has_button("清除筛选"));
        feed.set_empty_state(true, NewsFeedPanel::EmptyKind::Error, "Example Wire: HTTP 403");
        QTRY_VERIFY(has_button("重试"));
        QVERIFY(feed.width() <= 390);
        QVERIFY(has_button("来源"));
        qApp->removeTranslator(&zh_cn);
        QCoreApplication::processEvents();
        QCOMPARE(priority->currentText(), "URGENT");
        QCOMPARE(changed.size(), 1);
        QTRY_VERIFY(has_button("RETRY"));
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
