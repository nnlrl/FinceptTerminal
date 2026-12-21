#include "core/config/AppSettings.h"
#include "datahub/DataHub.h"
#include "screens/dashboard/widgets/NewsCategoryWidget.h"
#include "screens/dashboard/widgets/NewsWidget.h"
#include "screens/equity_research/EquityNewsTab.h"
#include "screens/equity_research/EquitySentimentTab.h"
#include "screens/watchlist/WatchlistHeadline.h"
#include "services/equity/EquitySentimentService.h"
#include "services/news/NewsHeadlineService.h"
#include "services/news/LocalHeadlineTranslator.h"
#include "services/portfolio/PortfolioService.h"
#include "storage/sqlite/CacheDatabase.h"
#include "ui/theme/ThemeManager.h"

#include <QDesktopServices>
#include <QTemporaryDir>
#include <QtTest>

using namespace fincept;
using namespace fincept::screens;
using namespace fincept::services;

// Keep the real title service, DataHub and news widgets. No account, provider,
// external browser or translation endpoint is needed for this test.
static NewsHeadlineService::Translate translate_title;
static QMultiMap<QString, NewsHeadlineService::Reply> pending;
namespace fincept::ui {
bool motion_enabled() { return false; }
} // namespace fincept::ui

namespace fincept::services {
NewsHeadlineService& NewsHeadlineService::instance() {
    static NewsHeadlineService service(
        [](const QString& text, const QString& target, auto reply) {
            if (translate_title)
                translate_title(text, target, std::move(reply));
            else
                pending.insert(text + target, reply);
        });
    return service;
}
QStringList PortfolioService::held_symbols() { return {"PRIVATE_HOLDING"}; }
namespace equity {
EquityResearchService::EquityResearchService(QObject* parent) : QObject(parent) {}
EquityResearchService& EquityResearchService::instance() {
    static EquityResearchService service;
    return service;
}
QString EquityResearchService::configured_newsapi_key() const { return {}; }
void EquityResearchService::fetch_news(const QString&, int, NewsProvider, bool) {}
EquitySentimentService::EquitySentimentService(QObject* parent) : QObject(parent) {}
EquitySentimentService& EquitySentimentService::instance() {
    static EquitySentimentService service;
    return service;
}
void EquitySentimentService::fetch_sentiment(const QString&, bool) {}
} // namespace equity
} // namespace fincept::services

// Only the tile frame normally brings in the account and trading stack.
namespace fincept::screens::widgets {
BaseWidget::BaseWidget(const QString&, QWidget* parent, const QString&) : QFrame(parent) {
    content_layout_ = new QVBoxLayout(this);
}
void BaseWidget::set_loading(bool) {}
void BaseWidget::set_error(const QString&) {}
void BaseWidget::set_title(const QString&) {}
void BaseWidget::set_configurable(bool) {}
void BaseWidget::retranslateUi() {}
void BaseWidget::showEvent(QShowEvent* e) { QFrame::showEvent(e); }
void BaseWidget::hideEvent(QHideEvent* e) { QFrame::hideEvent(e); }
void BaseWidget::changeEvent(QEvent* e) { QFrame::changeEvent(e); }
bool BaseWidget::eventFilter(QObject* o, QEvent* e) { return QFrame::eventFilter(o, e); }
bool BaseWidget::is_waiting_for_first_data() const { return true; }
void BaseWidget::set_css_cached(QWidget* w, const QString& css) { w->setStyleSheet(css); }
} // namespace fincept::screens::widgets

class TestNewsSurfaces : public QObject {
    Q_OBJECT
    QTemporaryDir settings;
    const QString en = "Fed holds rates as shares rise 10%";
    const QString zh = "美联储维持利率不变，股价上涨 10%";
    QList<QUrl> opened;
    Q_INVOKABLE void record(const QUrl& url) { opened.append(url); }

  private slots:
    void initTestCase() {
        QVERIFY(settings.isValid());
        app_settings::use_store_under(settings.path());
        ui::ThemeManager::instance().apply_appearance("Dark", "Menlo", 14, "Default");
        QDesktopServices::setUrlHandler("https", this, "record");
    }
    void cleanupTestCase() { QDesktopServices::unsetUrlHandler("https"); }

    // Set FINCEPT_TEST_NEWS_RUNTIME, FINCEPT_TEST_NEWS_PYTHON and FINCEPT_TEST_NEWS_SCRIPT
    // to run the same visible dashboard label against a real offline installation.
    void dashboard_headline_renders_both_languages_without_google() {
        const auto runtime = qEnvironmentVariable("FINCEPT_TEST_NEWS_RUNTIME");
        LocalHeadlineTranslator worker(qEnvironmentVariable("FINCEPT_TEST_NEWS_PYTHON"),
                                       qEnvironmentVariable("FINCEPT_TEST_NEWS_SCRIPT"), runtime, nullptr);
        auto& service = NewsHeadlineService::instance();
        translate_title = [&](const QString& title, const QString& target, auto reply) {
            if (!runtime.isEmpty())
                worker.translate(title, target, std::move(reply));
            else
                reply(true, target == "en" ? "Food trends" : "市场新闻", {});
        };
        auto restore = qScopeGuard([&] {
            translate_title = {};
            datahub::DataHub::instance().publish("news:general", QVariant::fromValue(QVector<NewsArticle>{}));
        });
        widgets::NewsWidget tile;
        tile.resize(1440, 330);
        tile.show();
        NewsArticle a;
        a.public_feed = true;
        a.feed_id = "test-kr";
        a.lang = "en";
        a.headline = "P&G Korea pivots to bet on people in AI era";
        a.source = "Korea Times";
        NewsArticle b = a;
        b.feed_id = "test-es";
        b.lang = "es";
        b.headline = "Picante, ácido y más chocolate: las nuevas tendencias que cambian el consumo de alimentos";
        b.source = "La Nación";
        datahub::DataHub::instance().publish("news:general", QVariant::fromValue(QVector<NewsArticle>{a, b}));
        QTRY_COMPARE(tile.findChildren<QLabel*>("nwHead").size(), 2);
        tile.grab();
        QTRY_VERIFY_WITH_TIMEOUT(!service.lookup(a).simplified.isEmpty() && !service.lookup(b).english.isEmpty() &&
                                     !service.lookup(b).simplified.isEmpty(),
                                 30000);
        const QRegularExpression han(QStringLiteral("[\\x{3400}-\\x{9fff}]"));
        for (const auto* label : tile.findChildren<QLabel*>("nwHead")) {
            const auto lines = label->text().split('\n');
            QCOMPARE(lines.size(), 2);
            QVERIFY(!lines.first().contains(han));
            QVERIFY(lines.last().contains(han));
            QVERIFY(label->height() >= 2 * label->fontMetrics().height());
            if (lines.first() != a.headline)
                QVERIFY(label->toolTip().contains(b.headline));
        }
        QVERIFY(pending.isEmpty());
    }

    void market_tile_obeys_consent_and_keeps_story_identity() {
        widgets::NewsWidget tile;
        tile.resize(430, 320);
        tile.show();
        RSSFeed feed;
        feed.id = "usr";
        feed.url = "https://example.test/private-feed";
        NewsArticle a;
        a.feed_id = feed.article_feed_id();
        a.headline = en;
        a.lang = "en";
        a.source = "Wire";
        a.time = "13:21";
        a.summary = "Private summary";
        a.link = "https://example.test/1";
        a.tickers = {"PRIVATE_HOLDING"};
        datahub::DataHub::instance().publish("news:general", QVariant::fromValue(QVector<NewsArticle>{a}));
        // An earlier cached snapshot can be replaced while the event loop runs.
        QTRY_VERIFY(tile.findChild<QLabel*>("nwHead") && tile.findChild<QLabel*>("nwHead")->text() == en);
        tile.grab();
        QVERIFY(pending.isEmpty());
        QVERIFY(NewsHeadlineService::instance().set_auto_translate(feed, true));
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), QStringList{en + "zh-CN"}, 1000);
        pending.take(en + "zh-CN")(true, zh, "en");
        auto* title = tile.findChild<QLabel*>("nwHead");
        QVERIFY(title);
        QCOMPARE(title->text(), en + "\n" + zh);
        QVERIFY(title->toolTip().contains(zh));
        QVERIFY(tile.findChild<QLabel*>("nwMeta")->text().contains(a.source));
        QCOMPARE(tile.findChild<QLabel*>("nwTime")->text(), a.time);
        QTest::mouseClick(title, Qt::LeftButton);
        QVERIFY(!opened.isEmpty());
        QCOMPARE(opened.takeLast(), QUrl(a.link));
        QVERIFY(NewsHeadlineService::instance().set_auto_translate(feed, false));
        QCOMPARE(title->text(), en);
        QVERIFY(!title->toolTip().contains(zh));
    }

    void category_and_market_share_public_work_but_not_private_titles() {
        widgets::NewsCategoryWidget category;
        widgets::NewsWidget market;
        category.resize(238, 280);
        market.resize(420, 280);
        category.show();
        market.show();
        NewsArticle a;
        a.feed_id = "public";
        a.public_feed = true;
        a.headline = en;
        a.lang = "en";
        a.source = "Wire A";
        a.time = "09:12";
        a.link = "https://example.test/public";
        auto b = a;
        b.feed_id = "unverified";
        b.public_feed = false;
        b.source = "Wire B";
        b.link = "https://example.test/other";
        auto& hub = datahub::DataHub::instance();
        hub.publish("news:general", QVariant::fromValue(QVector<NewsArticle>{a}));
        hub.publish("news:category:MARKETS", QVariant::fromValue(QVector<NewsArticle>{a, b}));
        auto buttons = [&]() {
            auto rows = category.findChildren<QPushButton*>();
            rows.removeIf([&](auto* button) { return !button->isVisible() || !button->toolTip().contains(en); });
            return rows;
        };
        QTRY_COMPARE_WITH_TIMEOUT(buttons().size(), 2, 1000);
        market.grab();
        category.grab();
        QCOMPARE(pending.keys(), QStringList{en + "zh-CN"});
        pending.take(en + "zh-CN")(true, zh, "en");
        QTRY_VERIFY(market.findChild<QLabel*>("nwHead")->toolTip().contains(zh));
        for (auto* button : buttons()) {
            const bool first = button->toolTip().contains(a.source);
            QVERIFY(first || button->toolTip().contains(b.source));
            QCOMPARE(button->toolTip().contains(zh), first);
            QCOMPARE(button->text().split('\n').size(), first ? 2 : 1);
            QVERIFY(button->text().startsWith("[09:12]"));
            QVERIFY(button->height() >= 2 * button->fontMetrics().height());
            QTest::mouseClick(button, Qt::LeftButton);
            QVERIFY(!opened.isEmpty());
            QCOMPARE(opened.takeLast(), QUrl(first ? a.link : b.link));
        }
        category.apply_config({{"category", "energy"}});
        QCOMPARE(category.config().value("category").toString(), "ENERGY");
        QTRY_VERIFY(buttons().isEmpty());
    }

    void equity_changes_symbol_and_pairs_third_language_without_sending_context() {
        EquityNewsTab tab;
        tab.resize(930, 560);
        tab.show();
        tab.set_symbol("OLD");
        auto& service = equity::EquityResearchService::instance();
        equity::NewsArticle article;
        article.title = en;
        article.publisher = "Example";
        article.url = "https://example.test/old";
        article.description = "A description that must not be sent";
        article.published_date = "2026-12-10T08:05:10Z";
        service.news_loaded("OLD", equity::NewsProvider::Auto, false, {article});
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), QStringList{en + "zh-CN"}, 1000);
        auto old_reply = pending.take(en + "zh-CN");
        tab.set_symbol("NEW");
        const QString fr = "La Fed maintient les taux et les actions montent de 10 %";
        auto current = article;
        current.title = fr;
        current.url = "https://example.test/current";
        service.news_loaded("NEW", equity::NewsProvider::Auto, false, {current});
        service.news_loaded("OLD", equity::NewsProvider::Auto, false, {article});
        old_reply(true, "不应显示的旧新闻", "en");
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), (QStringList{fr + "en", fr + "zh-CN"}), 1000);
        auto* title = tab.findChild<QLabel*>("newsTitle");
        QVERIFY(title);
        QCOMPARE(title->text(), fr);
        pending.take(fr + "zh-CN")(true, zh, "fr");
        QVERIFY(title->toolTip().contains(fr));
        pending.take(fr + "en")(true, en, "fr");
        QCOMPARE(title->text(), en + "\n" + zh);
        QVERIFY(title->toolTip().contains(fr));
        QCOMPARE(tab.findChild<QLabel*>("newsPublisher")->text(), current.publisher);
        QVERIFY(tab.findChild<QLabel*>("newsDate")->toolTip().contains(current.published_date));
        QCOMPARE(tab.findChild<QLabel*>("newsDesc")->text(), current.description);
        QTest::mouseClick(title, Qt::LeftButton);
        QVERIFY(!opened.isEmpty());
        QCOMPARE(opened.takeLast(), QUrl(current.url));
    }

    void watchlist_replaces_a_story_while_its_translation_is_pending() {
        QListWidget list;
        list.resize(220, 170);
        list.show();
        equity::NewsArticle a;
        a.title = "Shares drop by 7% after earnings";
        a.publisher = "Wire";
        a.url = "https://example.test/old";
        a.description = "Private description";
        new WatchlistHeadline(&list, a, "Wire · 10:05");
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), QStringList{a.title + "zh-CN"}, 1000);
        auto old = pending.take(a.title + "zh-CN");
        list.clear();
        a.title = en.repeated(4);
        a.url = "https://example.test/current";
        new WatchlistHeadline(&list, a, "Wire · 10:15");
        old(true, "旧新闻", "en");
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), QStringList{a.title + "zh-CN"}, 1000);
        pending.take(a.title + "zh-CN")(true, zh.repeated(4), "en");
        auto* item = list.item(0);
        auto* title = list.itemWidget(item)->findChild<QLabel*>("newsTitle");
        QVERIFY(title);
        QVERIFY(!title->toolTip().contains("旧新闻"));
        QVERIFY(title->toolTip().contains(a.title));
        QVERIFY(title->toolTip().contains(zh.repeated(4)));
        QVERIFY(title->toolTip().contains("10:15"));
        QCOMPARE(title->text().count(QChar(0x2026)), 2);
        QVERIFY(title->height() >= 2 * title->fontMetrics().height());
        QCOMPARE(item->data(Qt::UserRole + 1).toString(), a.url);
    }

    void sentiment_and_news_share_the_public_provider_and_keep_links() {
        EquitySentimentTab sentiment;
        EquityNewsTab news;
        sentiment.resize(860, 850);
        news.resize(840, 450);
        sentiment.show();
        news.show();
        sentiment.set_symbol("EX");
        news.set_symbol("EX");
        equity::NewsArticle a;
        a.title = zh;
        a.publisher = "Wire";
        a.url = "https://example.test/sentiment";
        equity::EquityResearchService::instance().news_loaded("EX", equity::NewsProvider::Auto, false, {a});
        equity::EquitySentimentSnapshot snapshot;
        snapshot.available = true;
        snapshot.articles = {{zh, a.publisher, {}, a.url, "BULLISH", 0.6}};
        equity::EquitySentimentService::instance().sentiment_loaded("EX", snapshot);
        QTRY_COMPARE_WITH_TIMEOUT(pending.keys(), QStringList{zh + "en"}, 1000);
        pending.take(zh + "en")(true, en, "zh-CN");
        auto* caption = sentiment.findChild<QPushButton*>("sentHeadline");
        QVERIFY(caption);
        QTRY_COMPARE(caption->text(), en + "\n" + zh);
        QCOMPARE(news.findChild<QLabel*>("newsTitle")->text(), en + "\n" + zh);
        QTest::mouseClick(caption, Qt::LeftButton);
        QVERIFY(!opened.isEmpty());
        QCOMPARE(opened.takeLast(), QUrl(a.url));
    }

    void offline_refresh_keeps_the_last_story_then_drops_its_late_translation() {
        EquityNewsTab tab;
        tab.resize(900, 480);
        tab.show();
        tab.set_symbol("TEST");
        auto& provider = equity::EquityResearchService::instance();
        equity::NewsArticle a;
        a.title = "Stocks rise after the central bank cuts rates";
        a.publisher = "Wire";
        provider.news_loaded("TEST", equity::NewsProvider::Auto, false, {a});
        QTRY_VERIFY_WITH_TIMEOUT(pending.contains(a.title + "zh-CN"), 1000);
        auto delayed = pending.take(a.title + "zh-CN");
        QPushButton* refresh = nullptr;
        for (auto* button : tab.findChildren<QPushButton*>())
            if (button->text() == "REFRESH")
                refresh = button;
        QVERIFY(refresh);
        refresh->click();
        provider.load_failed({"TEST", "News", {}, "Offline", "network"});
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto* original = tab.findChild<QLabel*>("newsTitle");
        QVERIFY(original && original->isVisible());
        QCOMPARE(original->text(), a.title);
        refresh->click();
        a.title = "Markets turn lower on the new inflation report";
        provider.news_loaded("TEST", equity::NewsProvider::Auto, false, {a});
        QTRY_VERIFY_WITH_TIMEOUT(pending.contains(a.title + "zh-CN"), 1000);
        pending.take(a.title + "zh-CN")(false, {}, {});
        delayed(true, "过期译文", "en");
        auto* title = tab.findChild<QLabel*>("newsTitle");
        QVERIFY(title);
        QCOMPARE(title->text(), a.title);
        QVERIFY(!title->toolTip().contains("过期译文"));
    }

    void localized_controls_keep_filter_keys_and_complete_long_titles() {
        QTranslator zh_cn;
        QVERIFY(zh_cn.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh_cn));
        ui::ThemeManager::instance().apply_appearance("Light", "Menlo", 18, "Default");
        widgets::NewsCategoryWidget category({{"category", "markets"}});
        auto* badge = category.findChild<QLabel*>();
        QVERIFY(badge);
        QCOMPARE(badge->text(), QStringLiteral("市场"));
        QCOMPARE(category.config().value("category").toString(), QStringLiteral("MARKETS"));
        widgets::NewsWidget market({{"region", "INDIA"}});
        QCOMPARE(market.findChild<QPushButton*>("nwMine")->text(), QStringLiteral("我的持仓"));
        QCOMPARE(market.config().value("region").toString(), QStringLiteral("INDIA"));
        market.show();
        NewsArticle up;
        up.region = "INDIA";
        up.headline = "Markets gain";
        up.sentiment = Sentiment::BULLISH;
        NewsArticle down = up;
        down.headline = "Markets slide";
        down.sentiment = Sentiment::BEARISH;
        datahub::DataHub::instance().publish("news:general", QVariant::fromValue(QVector<NewsArticle>{up, down}));
        QTRY_COMPARE(market.findChildren<QLabel*>("nwSent").size(), 2);
        for (auto* label : market.findChildren<QLabel*>("nwSent")) {
            const QString expected = label->text() == "▲" ? "情绪看涨" : "情绪看跌";
            QCOMPARE(label->toolTip(), expected);
        }

        EquityNewsTab tab;
        tab.resize(540, 520);
        tab.show();
        tab.set_symbol("TEST");
        equity::NewsArticle article;
        article.title = en.repeated(6);
        article.publisher = "Wire";
        auto& provider = equity::EquityResearchService::instance();
        provider.news_loaded("TEST", equity::NewsProvider::Auto, false, {article});
        QTRY_VERIFY_WITH_TIMEOUT(pending.contains(article.title + "zh-CN"), 1000);
        pending.take(article.title + "zh-CN")(true, zh.repeated(6), "en");
        auto* title = tab.findChild<QLabel*>("newsTitle");
        QVERIFY(title);
        QVERIFY(title->toolTip().contains(article.title));
        QVERIFY(title->toolTip().contains(zh.repeated(6)));
        QCOMPARE(title->text().count(QChar(0x2026)), 2);
        QVERIFY(title->height() >= 2 * title->fontMetrics().height());
        QCOMPARE(tab.findChild<QLabel*>("newsPublisher")->text(), article.publisher);
        QCOMPARE(tab.findChild<QComboBox*>()->currentText(), QStringLiteral("自动（GNews → Yahoo）"));
        QCOMPARE(tab.provider_key(), QStringLiteral("auto"));
        QVERIFY(tab.width() <= 540);
        provider.news_loaded("TEST", equity::NewsProvider::Auto, false, {});
        qApp->removeTranslator(&zh_cn);
        auto has_status = [&] {
            for (auto* label : tab.findChildren<QLabel*>())
                if (label->isVisible() && label->text() == "No news found for TEST")
                    return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(has_status(), 500);
    }
    void visible_widget_restores_both_lines_from_disk_without_another_request() {
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&translator));
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        auto& db = CacheDatabase::instance();
        QVERIFY(db.open(folder.filePath("headlines.db")).is_ok());
        const auto close = qScopeGuard([&] { db.close(); });
        NewsArticle a;
        a.feed_id = "public-restore";
        a.public_feed = true;
        a.headline = en;
        a.lang = "en";
        {
            NewsHeadlineService seed([this](QString, QString, auto reply) { reply(true, zh, "en"); });
            seed.request(a);
            QTRY_COMPARE(seed.lookup(a).simplified, zh);
        }
        QLabel label;
        label.resize(800, 100);
        NewsCompactHeadline title(&label);
        title.set_article(a);
        label.show();
        QTRY_COMPARE(label.text(), en + "\n" + zh);
        QVERIFY(label.toolTip().contains(zh));
        QVERIFY(!pending.contains(en + "zh-CN"));
        QVERIFY(qApp->removeTranslator(&translator));
    }
};
QTEST_MAIN(TestNewsSurfaces)
#include "tst_news_surfaces.moc"
