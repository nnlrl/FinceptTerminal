// Manual QA companion, linked only into a temporary copy of the macOS executable.
// Never type credentials or submit populated forms. Launch via walk_macos.py only.
#include "app/DockScreenRouter.h"
#include "app/WindowFrame.h"
#include "auth/AuthManager.h"
#include "auth/InactivityGuard.h"
#include "screens/auth/LoginScreen.h"
#include "core/i18n/LanguageManager.h"
#include "no_auth/Config.h"
#include "screens/common/ISectionLinked.h"
#include "screens/news/NewsCommandBar.h"
#include "screens/news/NewsDetailPanel.h"
#include "screens/news/NewsDetailText.h"
#include "services/news/NewsNlpService.h"
#include <QRegularExpression>
#include "screens/news/NewsFeedPanel.h"
#include "screens/news/NewsScreen.h"
#include "screens/news/dialogs/RssFeedManagerDialog.h"
#include "services/news/NewsHeadlineService.h"
#include "screens/settings/SettingsScreen.h"
#include "services/ai_quant_lab/AIQuantLabTypes.h"
#include "ui/theme/ThemeManager.h"
#include "ui/widgets/LanguageSwitcher.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QTabBar>
#include <QTimer>

#include <algorithm>
#include <cstdio>

namespace {

void settle(int ms) {
    QEventLoop events;
    QTimer::singleShot(ms, &events, &QEventLoop::quit);
    events.exec();
}

bool exposed(const QWidget* widget) {
    return widget && widget->isVisible() && !widget->visibleRegion().isEmpty();
}

// A QScrollArea can cover every pixel of its parent. Check the actual descendants too.
bool visible_page(QWidget* page) {
    if (!page || !page->isVisible())
        return false;
    if (exposed(page))
        return true;
    for (auto* child : page->findChildren<QWidget*>())
        if (child->window() == page->window() && exposed(child))
            return true;
    return false;
}

QStringList content(QWidget* page) {
    QStringList text;
    for (auto* w : page->findChildren<QWidget*>()) {
        if (!exposed(w))
            continue;
        if (auto* label = qobject_cast<QLabel*>(w))
            text << label->text();
        if (auto* button = qobject_cast<QAbstractButton*>(w))
            text << button->text();
        if (auto* combo = qobject_cast<QComboBox*>(w); combo && !combo->isEditable())
            text << combo->currentText();
        if (auto* line = qobject_cast<QLineEdit*>(w))
            text << line->placeholderText();
        if (auto* bar = qobject_cast<QTabBar*>(w))
            for (int i = 0; i < bar->count(); ++i)
                if (bar->isTabVisible(i) && bar->rect().intersects(bar->tabRect(i)))
                    text << bar->tabText(i);
        if (auto* header = qobject_cast<QHeaderView*>(w); header && header->model())
            for (int i = 0; i < header->count(); ++i) {
                const int x = header->sectionViewportPosition(i);
                if (!header->isSectionHidden(i) && x + header->sectionSize(i) > 0 && x < header->length() &&
                    x < (header->orientation() == Qt::Horizontal ? header->width() : header->height()))
                    text << header->model()->headerData(i, header->orientation()).toString();
            }
    }
    for (QString& s : text)
        s = s.simplified().left(400);
    text.removeAll(QString());
    text.removeDuplicates();
    return text;
}

bool capture(QPointer<QWidget> page, const QString& key) {
    const QString base = qEnvironmentVariable("WALK_OUTPUT") + "/" + key;
    QDir().mkpath(QFileInfo(base).absolutePath());
    auto& theme = fincept::ui::ThemeManager::instance();
    QJsonObject row{{"visible", false}, {"theme", theme.current_theme_name()}, {"px", theme.font_size_px()},
                    {"system", QLocale::system().name()},
                    {"language", fincept::i18n::LanguageManager::instance().current_language()}};
    if (visible_page(page)) {
        QPointer<QWidget> window = page->window();
        QImage image = window->grab().toImage();
        if (!window || !visible_page(page))
            return false;
        if (image.size() != window->size())
            image = image.scaled(window->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage region = image.copy(QRect(page->mapTo(window, QPoint(0, 0)), page->size()));
        const QImage sample = region.scaled(120, 80);
        QSet<QRgb> colors;
        for (int y = 0; y < sample.height(); ++y)
            for (int x = 0; x < sample.width(); ++x)
                colors.insert(sample.pixel(x, y));
        row["painted"] = colors.size() > 2;
        row["visible"] = !QApplication::activeModalWidget() || QApplication::activeModalWidget() == window;
        row["width"] = image.width();
        row["height"] = image.height();
        row["text"] = QJsonArray::fromStringList(content(page));
        if (!image.save(base + ".png"))
            return false;
    }
    QFile file(base + ".json");
    const auto bytes = QJsonDocument(row).toJson();
    std::fprintf(stderr, "WALK %s visible=%d\n", qPrintable(key), int(row["visible"].toBool()));
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && row["visible"].toBool();
}

bool skip_setup() {
    for (auto* top : QApplication::topLevelWidgets()) {
        auto* skip = top->findChild<QPushButton*>("setupLinkBtn");
        if (!exposed(skip) || skip->text() != QCoreApplication::translate("fincept::screens::SetupScreen", "Skip for now"))
            continue;
        if (!capture(top, "startup/setup"))
            return false;
        QTimer::singleShot(180, top, [] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (box && box->text().contains("Python") && box->button(QMessageBox::No) &&
                box->button(QMessageBox::Yes)) {
                capture(box, "startup/skip");
                box->button(QMessageBox::Yes)->click();
            }
        });
        skip->click();
        return true;
    }
    return false;
}

[[maybe_unused]] bool account_walk(QPointer<fincept::WindowFrame> frame) {
    auto click = [frame](const char* context, const char* name, const QString& key) {
        if (!frame)
            return false;
        for (auto* b : frame->findChildren<QPushButton*>()) {
            if (exposed(b) && b->isEnabled() && b->accessibleName() == QCoreApplication::translate(context, name)) {
                b->click();
                settle(250);
                return capture(frame.data(), "startup/" + key);
            }
        }
        return false;
    };
    constexpr auto login = "fincept::screens::LoginScreen";
    constexpr auto reset = "fincept::screens::ForgotPasswordScreen";
    constexpr auto signup = "fincept::screens::RegisterScreen";
    return click(login, "Sign in", "login-empty") && click(login, "Forgot password", "forgot") &&
           click(reset, "Send verification code", "forgot-empty") && click(reset, "Back to sign in", "login") &&
           click(login, "Create an account", "register") && click(signup, "Create account", "register-empty") &&
           click(signup, "Go to sign in", "back");
}

// Included only by the manual visual walk. The terminal receives a normal service
// notification after the isolated cache has been populated by a controlled transport.
struct Fixture {
    QString id, language, original, english, chinese, region, category;
};

[[maybe_unused]] bool controlled_news(QPointer<fincept::screens::NewsScreen> page) {
    using namespace fincept::services;
    using namespace fincept::screens;
    const QVector<Fixture> fixtures{
        {"Alpha", "en", "Fed holds rates steady", "Fed holds rates steady", "美联储维持利率不变", "US", "ECONOMIC"},
        {"Beta", "zh", "铜价下跌百分之二", "Copper falls two percent", "铜价下跌百分之二", "CHINA", "MARKETS"},
        {"Gamma", "fr", "La banque centrale baisse les taux", "Central bank cuts rates", "央行下调利率", "EU", "MARKETS"},
        {"Delta", "zh", "AAPL 股价上涨", "AAPL shares rise", "AAPL 股价上涨", "US", "TECH"},
    };
    if (!page)
        return false;
    QPointer<NewsCommandBar> bar = page->findChild<NewsCommandBar*>();
    QPointer<NewsFeedPanel> feed = page->findChild<NewsFeedPanel*>();
    QPointer<NewsDetailPanel> detail = page->findChild<NewsDetailPanel*>();
    if (!bar || !feed || !detail)
        return false;
    NewsHeadlineService::instance().pause_requests(600000);
    QVector<NewsArticle> articles;
    QStringList outbound;
    NewsHeadlineService service([&](const QString& text, const QString& target, auto reply) {
        for (const auto& f : fixtures) {
            if (text == f.original) {
                outbound << f.id + "/" + target;
                reply(true, target == "en" ? f.english : f.chinese, f.language);
                return;
            }
        }
        outbound << "UNEXPECTED";
        reply(false, {}, {});
    });
    for (const auto& f : fixtures) {
        NewsArticle a;
        a.id = "test-" + f.id;
        a.headline = f.original;
        a.source = "Wire" + f.id;
        a.link = "https://example.test/" + f.id;
        a.summary = "Original summary " + f.id;
        a.feed_id = "demo-" + f.id;
        a.public_feed = true;
        a.category = f.category;
        a.region = f.region;
        a.lang = f.language;
        a.priority = f.id == "Gamma" ? Priority::URGENT : Priority::ROUTINE;
        a.sort_ts = QDateTime::currentSecsSinceEpoch() - articles.size() * 60;
        a.time = QDateTime::fromSecsSinceEpoch(a.sort_ts).toString("HH:mm");
        articles.append(a);
        const auto cold = service.request(a);
        if (cold.original != a.headline || !cold.english.isEmpty() || !cold.simplified.isEmpty())
            return false;
    }
    // Disk loads and writes are asynchronous. Drive the event loop until the
    // isolated cache contains all four complete pairs, or fail on timeout.
    auto committed = [&] {
        if (outbound.size() != 5 || !service.pending_writes().isEmpty())
            return false;
        for (int i = 0; i < articles.size(); ++i) {
            const auto pair = NewsHeadlineService::cached(articles[i]);
            const auto& f = fixtures[i];
            if (pair.english != f.english || pair.simplified != f.chinese || pair.original != f.original)
                return false;
        }
        return true;
    };
    for (int i = 0; i < 200 && !committed(); ++i)
        settle(30);
    std::fprintf(stderr, "NEWS cold=%lld committed=%d\n", static_cast<long long>(articles.size()), int(committed()));
    if (!committed())
        return false;
    outbound.sort();
    std::fprintf(stderr, "NEWS targets %s\n", qPrintable(outbound.join(",")));
    bool ok = outbound == QStringList{"Alpha/zh-CN", "Beta/en", "Delta/en", "Gamma/en", "Gamma/zh-CN"};
    for (int n = 0; n < 12 && feed && feed->model()->rowCount() != 4; ++n) {
        emit NewsService::instance().articles_updated(articles);
        settle(320);
    }
    auto check = [&](const QString& key, QStringList expected) {
        settle(460);
        if (!feed || !page)
            return false;
        QStringList ids;
        for (int i = 0; i < feed->model()->rowCount(); ++i) {
            const auto a = feed->model()->article_at(i);
            if (std::none_of(articles.begin(), articles.end(), [&](const NewsArticle& test) {
                    return a.id == test.id && a.link == test.link && a.source == test.source &&
                           a.sort_ts == test.sort_ts && a.headline == test.headline;
                }))
                return false;
            ids << a.id.mid(5);
        }
        ids.sort();
        expected.sort();
        std::fprintf(stderr, "NEWS %s rows=[%s] expected=[%s]\n", qPrintable(key), qPrintable(ids.join(",")),
                     qPrintable(expected.join(",")));
        return capture(page.data(), "news/" + key) && ids == expected;
    };
    const QStringList all{"Alpha", "Beta", "Gamma", "Delta"};
    if (!check("wire", all))
        return false;
    for (const auto& f : fixtures) {
        if (!feed || !detail)
            return false;
        const auto index = feed->model()->index_for_article("test-" + f.id);
        const auto tooltip = index.data(Qt::ToolTipRole).toString();
        feed->list_view()->clicked(index);
        settle(300);
        if (!detail || !feed || !page)
            return false;
        auto* label = detail->findChild<QLabel*>("newsDetailHeadline");
        const auto lines = label ? label->text().split('\n') : QStringList{};
        const bool matched = index.isValid() && exposed(label) && lines.value(0) == f.english &&
                             lines.value(1) == f.chinese && lines.contains(f.original) &&
                             tooltip.contains(f.english) && tooltip.contains(f.chinese) &&
                             detail->current_article_link() == "https://example.test/" + f.id;
        std::fprintf(stderr, "NEWS detail %s match=%d lines=%s\n", qPrintable(f.id), int(matched),
                     qPrintable(lines.join(" | ")));
        ok &= capture(page.data(), "news/detail-" + f.id) && matched;
        detail->close_panel();
        settle(160);
    }
    if (!page || !bar)
        return false;
    page->open_section("clusters", {});
    settle(500);
    ok &= capture(page.data(), "news/clusters");
    if (!page)
        return false;
    page->open_section("wire", {});
    settle(400);
    if (!page || !bar)
        return false;
    QPointer<QWidget> frame = page->window();
    const auto before = frame->size();
    frame->resize(2800, 960);
    settle(250);
    auto filters = [&](QString lang) {
        if (!bar)
            return false;
        QPointer<QLineEdit> search = bar->findChild<QLineEdit*>("newsCommandBarSearch");
        QPointer<QComboBox> region, priority;
        for (auto* combo : bar->findChildren<QComboBox*>()) {
            if (combo->findData("EUROPE") >= 0)
                region = combo;
            if (combo->findData("URGENT") >= 0)
                priority = combo;
        }
        if (!exposed(search) || !exposed(region) || !exposed(priority))
            return false;
        auto pill = [&](QString name) {
            if (bar)
                for (auto* b : bar->findChildren<QPushButton*>())
                    if (exposed(b) && b->text() == name) {
                        b->click();
                        return true;
                    }
            return false;
        };
        bool result = pill(lang == "zh" ? "市场" : "MKT");
        result &= check(lang + "-category", {"Beta", "Gamma"});
        if (!region || !priority)
            return false;
        region->setCurrentIndex(region->findData("EUROPE"));
        result &= check(lang + "-region", {"Gamma"});
        if (!region || !priority)
            return false;
        region->setCurrentIndex(region->findData("ALL"));
        priority->setCurrentIndex(priority->findData("URGENT"));
        result &= check(lang + "-priority", {"Gamma"});
        if (!search || !priority)
            return false;
        priority->setCurrentIndex(priority->findData("ALL"));
        result &= pill(lang == "zh" ? "全部" : "ALL");
        search->setText("WireDelta");
        result &= check(lang + "-source", {"Delta"});
        if (!search)
            return false;
        search->setText("nonexistent-12345");
        result &= check(lang + "-empty", {});
        if (!search)
            return false;
        search->clear();
        return check(lang + "-all", all) && result;
    };
    ok &= filters("zh");
    if (!bar)
        return false;
    QPointer<QPushButton> sources;
    for (auto* button : bar->findChildren<QPushButton*>())
        if (exposed(button) && button->toolTip() == NewsCommandBar::tr("Manage RSS feed sources"))
            sources = button;
    if (sources) {
        QTimer::singleShot(350, bar, [] {
            if (auto* dlg = qobject_cast<RssFeedManagerDialog*>(QApplication::activeModalWidget())) {
                capture(dlg, "news/sources");
                dlg->reject();
            }
        });
        sources->click();
    }
    ok &= QFileInfo::exists(qEnvironmentVariable("WALK_OUTPUT") + "/news/sources.png");
    fincept::i18n::LanguageManager::instance().set_language("en");
    settle(480);
    ok &= filters("en");
    if (frame)
        frame->resize(before);
    return ok;
}

[[maybe_unused]] bool walk_sections(QPointer<QWidget> page, const QString& id) {
    static const QHash<QString, QString> sections = {
        {"derivatives", "pricer chain strategy scenarios curves credit book"},
        {"equity_research", "financials filings analysis technicals peers news sentiment valuation dividends "
                            "earnings options analyst ownership"},
        {"equity_trading", "positions holdings orders fills funds stats ticket"},
        {"backtesting", "performance risk trades exposure costs optimize walk_forward monte_carlo compare "
                        "assumptions runs research"},
        {"ma_analytics", "deals comparison"},
        {"alt_investments", "private_markets real_estate fund_analytics allocation credit_dd analyzers"},
        {"news", "clusters wire"},
        {"settings", "appearance keybindings notifications credentials data_sources data_connections "
                     "llm_config ai_agents mcp_servers python_env security general"},
    };
    auto keys = sections.value(id).split(' ', Qt::SkipEmptyParts);
    if (id == "ai_quant_lab")
        for (const auto& module : fincept::services::quant::all_quant_modules())
            keys << module.id;
    bool ok = true;
    for (const auto& key : keys) {
        if (!visible_page(page))
            return false;
        if (auto* settings = qobject_cast<fincept::screens::SettingsScreen*>(page.data()))
            settings->open_section(key);
        else if (auto* linked = dynamic_cast<fincept::screens::ISectionLinked*>(page.data());
                 !linked || !linked->open_section(key, {})) {
            std::fprintf(stderr, "WALK section unavailable %s %s\n", qPrintable(id), qPrintable(key));
            ok = false;
            continue;
        }
        settle(185);
        if (!capture(page, "sections/" + id + "/" + key))
            ok = false;
    }
    return ok;
}

// Exercise the production singleton without a signed-in account or a synthetic
// translation transport. The signed-out build tests the detail widget in isolation.
bool local_news(fincept::WindowFrame* frame, bool installed) {
    using namespace fincept::services;
    using namespace fincept::screens;
    auto& service = NewsHeadlineService::instance();
    QVector<NewsArticle> articles;
    const auto add = [&](QString lang, QString title, QString url) {
        NewsArticle a;
        a.id = "local-" + lang;
        a.feed_id = a.id;
        a.public_feed = true;
        a.lang = lang;
        a.headline = title;
        a.link = url;
        a.source = a.id;
        a.sort_ts = QDateTime::currentSecsSinceEpoch() - articles.size() * 60;
        articles.append(a);
    };
    add("en", "Bank of Canada lowers policy rate to 2¼%", "https://www.bankofcanada.ca/2025/10/fad-press-release-2025-10-29/");
    add("zh", "2025年10月份居民消费价格同比上涨0.2%", "https://www.stats.gov.cn/sj/zxfbhjd/202511/t20251109_1961826.html");
    add("fr", "En septembre 2025, les prix à la consommation baissent de 1,0 % sur un mois et augmentent de 1,2 % sur un an",
        "https://www.insee.fr/fr/statistiques/8655430");
    articles.first().summary = "The Bank of Canada today reduced its target for the overnight rate by 25 basis points to 2.25%.";
    for (const auto& a : articles) {
        const auto cold = service.cached(a);
        if (!cold.english.isEmpty() || !cold.simplified.isEmpty() || service.request(a).lines() != QStringList{a.headline})
            return false;
    }
    const auto ready = [&] {
        return std::all_of(articles.begin(), articles.end(), [&](const auto& a) {
            const auto pair = service.lookup(a);
            return !pair.english.isEmpty() && !pair.simplified.isEmpty();
        });
    };
    for (int i = 0; i < (installed ? 600 : 20) && !ready(); ++i)
        settle(100);
    const QRegularExpression han(QStringLiteral("[\\x{3400}-\\x{9fff}]"));
    for (const auto& a : articles) {
        const auto pair = service.lookup(a);
        std::fprintf(stderr, "LOCAL cold %s %s\n", qPrintable(a.lang), qPrintable(pair.lines(true).join(" | ")));
        if (installed ? (!ready() || pair.english.contains(han) || !pair.simplified.contains(han) ||
                         (a.lang == "en" && pair.english != a.headline) || (a.lang == "zh" && pair.simplified != a.headline))
                      : pair.lines() != QStringList{a.headline})
            return false;
    }
    NewsDetailText standalone([](const QString& text, const QString& target, auto reply) {
        NewsNlpService::instance().translate_text(text, target, std::move(reply));
    }, [] { return QStringLiteral("zh-CN"); });
    QPointer<NewsDetailText> view = &standalone;
    if constexpr (fincept::no_auth::kNoAuth) {
        auto* router = frame->dock_router();
        router->navigate("news", true);
        settle(1200);
        auto* page = router->screen_widget("news");
        auto* feed = page ? page->findChild<NewsFeedPanel*>() : nullptr;
        auto* panel = page ? page->findChild<NewsDetailPanel*>() : nullptr;
        if (!feed || !panel)
            return false;
        for (int i = 0; i < 12 && feed->model()->rowCount() != articles.size(); ++i) {
            emit NewsService::instance().articles_updated(articles);
            settle(320);
        }
        for (auto it = articles.crbegin(); it != articles.crend(); ++it) {
            const auto index = feed->model()->index_for_article(it->id);
            if (!index.isValid())
                return false;
            feed->list_view()->clicked(index);
            settle(320);
            auto* title = panel->findChild<QLabel*>("newsDetailHeadline");
            if (!exposed(title) || panel->current_article_link() != it->link ||
                title->text().split('\n') != service.lookup(*it).lines(true) || !capture(page, "local/" + it->lang))
                return false;
            if (it->lang != "en")
                panel->close_panel();
        }
        view = panel->findChild<NewsDetailText*>();
    } else {
        standalone.set_article(articles.first());
        standalone.resize(520, 180);
        standalone.show();
        settle(200);
    }
    auto* button = view ? view->findChild<QPushButton*>() : nullptr;
    auto* label = view ? view->findChild<QLabel*>() : nullptr;
    if (!exposed(button) || !label || label->text() != articles.first().summary)
        return false;
    button->click();
    for (int i = 0; i < 300 && view && !button->isEnabled(); ++i)
        settle(100);
    if (!view || !button->isEnabled() || !capture(view.data(), "local/result"))
        return false;
    std::fprintf(stderr, "LOCAL detail %s | %s\n", qPrintable(button->text()), qPrintable(label->text()));
    if (installed) {
        if (!label->text().contains(han) || !label->text().contains("2.25"))
            return false;
        button->click();
    } else if (button->text() != QCoreApplication::translate("fincept::screens::NewsDetailText", "TRANSLATION FAILED — RETRY")) {
        return false;
    }
    return label->text() == articles.first().summary && capture(view.data(), "local/original");
}

int walk() {
    if (!skip_setup())
        return 2;
    settle(2200);
    QPointer<fincept::WindowFrame> frame;
    for (auto* top : QApplication::topLevelWidgets())
        if (exposed(top) && qobject_cast<fincept::WindowFrame*>(top))
            frame = qobject_cast<fincept::WindowFrame*>(top);
    if (!frame || fincept::auth::InactivityGuard::instance().is_terminal_locked())
        return 3;
    const bool narrow = qEnvironmentVariableIsSet("WALK_NARROW");
    if (narrow)
        fincept::ui::ThemeManager::instance().apply_font({}, 18);
    frame->showNormal();
    frame->resize(narrow ? QSize(1024, 768) : QSize(1440, 960));
    settle(450);
    if (!frame || !capture(frame.data(), "startup/frame"))
        return 4;
    auto& manager = fincept::i18n::LanguageManager::instance();
    if (manager.current_language() != qEnvironmentVariable("WALK_EXPECT"))
        return 5;
    if (qEnvironmentVariableIsSet("WALK_LOCAL"))
        return local_news(frame, qEnvironmentVariableIntValue("WALK_LOCAL") == 1) ? 0 : 15;
    const auto language = qEnvironmentVariable("WALK_SWITCH");
    if constexpr (!fincept::no_auth::kNoAuth) {
        if (!account_walk(frame))
            return 6;
        if (!language.isEmpty()) {
            const auto label = fincept::i18n::LanguageManager::native_name(language);
            for (auto* picker : frame->findChildren<fincept::ui::LanguageSwitcher*>()) {
                if (!exposed(picker))
                    continue;
                QTimer::singleShot(180, picker, [picker, label] {
                    for (auto* menu : picker->findChildren<QMenu*>()) {
                        if (!exposed(menu))
                            continue;
                        capture(menu, "startup/languages");
                        for (auto* action : menu->actions())
                            if (action->text() == label) {
                                menu->close();
                                action->trigger();
                                return;
                            }
                        menu->close();
                    }
                });
                picker->click();
                break;
            }
        }
        settle(300);
        return capture(frame.data(), "startup/after") && (language.isEmpty() || manager.current_language() == language)
                   ? 0 : 7;
    }
    QPointer<fincept::DockScreenRouter> router = frame->dock_router();
    const auto& auth = fincept::auth::AuthManager::instance();
    if (!router || auth.is_authenticated() || auth.is_loading() || !auth.fincept_api_key().isEmpty() ||
        frame->findChild<fincept::screens::LoginScreen*>())
        return 8;
    for (const auto* id : {"profile", "support", "geopolitics", "maritime", "quantlib"}) {
        if (router->all_screen_ids().contains(id) || router->screen_widget(id))
            return 8;
    }
    std::fprintf(stderr, "NO_AUTH signed out, no key, no login screen or restricted docks\n");
    if (!language.isEmpty()) {
        router->navigate("settings", true);
        settle(600);
        auto* page = router ? router->screen_widget("settings") : nullptr;
        if (!capture(page, "startup/settings"))
            return 9;
        for (auto* combo : page->findChildren<QComboBox*>()) {
            if (exposed(combo) && combo->findData("zh_CN") >= 0 && combo->findData("en") >= 0) {
                combo->setCurrentIndex(combo->findData(language));
                settle(650);
                return router && capture(router->screen_widget("settings"), "startup/after") &&
                               manager.current_language() == language ? 0 : 10;
            }
        }
        return 11;
    }
    if (qEnvironmentVariableIsSet("WALK_NEWS")) {
        router->navigate("news", true);
        settle(1300);
        return router && controlled_news(qobject_cast<fincept::screens::NewsScreen*>(router->screen_widget("news")))
                   ? 0 : 14;
    }
    auto ids = router->all_screen_ids();
    const auto targets = qEnvironmentVariable("WALK_ONLY").split(',', Qt::SkipEmptyParts);
    ids.sort();
    bool ok = true;
    for (const QString& id : ids) {
        if (!targets.isEmpty() && !targets.contains(id))
            continue;
        if (!router || !frame || fincept::auth::InactivityGuard::instance().is_terminal_locked())
            return 12;
        std::fprintf(stderr, "WALK navigating %s\n", qPrintable(id));
        router->navigate(id, true);
        settle(650);
        if (!router || !capture(router->screen_widget(id), "dock/" + id))
            ok = false;
        else if (!walk_sections(router->screen_widget(id), id))
            ok = false;
    }
    return ok ? 0 : 13;
}

void register_walk() {
    if (!qEnvironmentVariableIsSet("WALK_OUTPUT"))
        return;
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QTimer::singleShot(1500, QCoreApplication::instance(), [] {
        const int rc = walk();
        std::fprintf(stderr, "WALK exit %d\n", rc);
        QCoreApplication::exit(rc);
    });
}
} // namespace

Q_COREAPP_STARTUP_FUNCTION(register_walk)
