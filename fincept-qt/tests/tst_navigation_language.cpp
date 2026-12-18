// Native checks in both editions with an isolated FINCEPT_DATA_DIR and English system locale:
// 1. Open Settings > General, switch to English and restart. Confirm File and Navigate
//    remain English. Switch to 简体中文, restart and verify 文件 and 导航.
// 2. Ctrl+K → 切换全屏 → Enter and F11 should toggle the same window in both directions.
//    Check 自选股, Watchlist and wl all open the same page. No-auth must omit 个人资料,
//    退出登录 and Chat Mode in both search and recent picks.
// 3. At 14 and 24 px, narrow and restore the window. Check the overflow menu, rename a
//    tab to a custom name, and verify the name survives switching. Open the recovery
//    dialog on an isolated unclean session and check Skip and invalid-snapshot feedback.

#include "core/actions/ActionDef.h"
#include "core/command/CommandIndex.h"
#include "core/command/CommandSeed.h"
#include "core/i18n/LanguageManager.h"
#include "storage/repositories/SettingsRepository.h"
#include "ui/navigation/FKeyBar.h"
#include "ui/navigation/search/SearchField.h"
#include "ui/theme/ThemeManager.h"

#include <QDialogButtonBox>
#include <QToolButton>
#include <QtTest>

using namespace fincept;

class NavigationLanguage : public QObject {
    Q_OBJECT

  private slots:
    void first_launch() {
        QLocale::setDefault(QLocale::English);
        SettingsRepository::instance().remove("general.language");
        auto& language = i18n::LanguageManager::instance();
        language.initialize();
        QCOMPARE(language.current_language(), "zh_CN");
        QCOMPARE(QCoreApplication::translate("fincept::ui::ToolBar", "CHAT"), "聊天");
    }

    void explicit_choice_survives_failed_read() {
        auto& repo = SettingsRepository::instance();
        auto& language = i18n::LanguageManager::instance();
        language.set_language("en");
        repo.fail_reads = true;
        language.initialize();
        repo.fail_reads = false;
        QCOMPARE(language.current_language(), "zh_CN");
        language.initialize();
        QCOMPARE(language.current_language(), "en");
        language.set_language("zh_CN");
        language.initialize();
        QCOMPARE(language.current_language(), "zh_CN");
    }

    void recovery_before_database_open() {
        auto& language = i18n::LanguageManager::instance();
        language.set_language("en");
        language.use_startup_language();
        QCOMPARE(QObject::tr("Restore latest backup"), "恢复最新备份");
        QCOMPARE(QCoreApplication::translate("fincept::screens::CrashRecoveryDialog", "Cannot restore this session"),
                 "无法恢复此会话");
        language.initialize();
        QCOMPARE(QObject::tr("Restore latest backup"), "Restore latest backup");
    }

    void action_labels() {
        auto& language = i18n::LanguageManager::instance();
        language.set_language("zh_CN");
        ActionDef action;
        action.id = "frame.toggle_fullscreen";
        action.display = "Toggle Fullscreen";
        QCOMPARE(action.display_name(), "切换全屏");
        QCOMPARE(QCoreApplication::translate("fincept::DockScreenRouter", "Rename Tab…"), "重命名选项卡…");
        QCOMPARE(QCoreApplication::translate("fincept::ui::ToolBar", "Fullscreen\tF11"), "全屏\tF11");
        language.set_language("en");
        QCOMPARE(action.display_name(), "Toggle Fullscreen");
    }

    void navigation_controls() {
        auto& language = i18n::LanguageManager::instance();
        language.set_language("zh_CN");
        ui::TabBar bar;
        ui::search::SearchField search;
        bar.resize(440, bar.height());
        bar.show();
        search.show();
        QDialogButtonBox buttons(QDialogButtonBox::Cancel);
        QCOMPARE(search.placeholderText(), "搜索代码、页面、操作…");
        QVERIFY(buttons.button(QDialogButtonBox::Cancel)->text().contains("取消"));
        QSignalSpy targets(&bar, &ui::TabBar::tab_changed);
        QPushButton* dashboard = nullptr;
        for (auto* tab : bar.findChildren<QPushButton*>()) {
            if (tab->text() == "仪表盘")
                dashboard = tab;
            QVERIFY(tab->text() != "个人资料");
        }
        QVERIFY(dashboard);
        for (int size : {14, 24}) {
            ui::ThemeManager::instance().apply_font("Helvetica", size);
            QCoreApplication::processEvents();
            QVERIFY(dashboard->width() >= dashboard->fontMetrics().horizontalAdvance(dashboard->text()));
            QVERIFY(dashboard->height() >= dashboard->fontMetrics().height());
            auto* overflow = bar.findChild<QToolButton*>();
            QVERIFY(overflow && overflow->isVisible());
        }
        dashboard->click();
        QCOMPARE(targets.takeFirst().first().toString(), "dashboard");
        language.set_language("en");
        QTRY_COMPARE(dashboard->text(), "DASHBOARD");
        QCOMPARE(search.placeholderText(), "Search symbols, screens, actions…");
    }

    void command_search() {
        i18n::LanguageManager::instance().set_language("zh_CN");
        command::CommandRegistry registry;
        command::seed::install(registry);
        command::CommandIndex index;
        index.rebuild(registry.items());
        QCOMPARE(index.screen_for("自选股"), "watchlist");
        QCOMPARE(index.screen_for("Watchlist"), "watchlist");
        QCOMPARE(index.screen_for("wl"), "watchlist");
        QCOMPARE(index.screen_for("另类投资"), "alt_investments");
        QCOMPARE(index.screen_for("Alt. Investments"), "alt_investments");
        QVERIFY(index.screen_for("个人资料").isEmpty());
        QVERIFY(index.screen_for("profile").isEmpty());
        QVERIFY(!registry.contains("shell.logout"));
        auto owned = registry.item("screen:dashboard");
        owned.owner = "custom";
        owned.title = "我的主页";
        registry.register_item(owned);
        i18n::LanguageManager::instance().set_language("en");
        command::seed::install(registry);
        QCOMPARE(registry.item("screen:watchlist").title, "Watchlist");
        QCOMPARE(registry.item(owned.id).title, "我的主页");
    }
};

QTEST_MAIN(NavigationLanguage)
#include "tst_navigation_language.moc"
