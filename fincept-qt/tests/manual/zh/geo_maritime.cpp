// Offscreen component regression. Only linked into the temporary network-denied QA executable.
#include "auth/AuthManager.h"
#include "core/i18n/LanguageManager.h"
#include "screens/geopolitics/GeopoliticsScreen.h"
#include "screens/geopolitics/HDXDataPanel.h"
#include "screens/maritime/MaritimeScreen.h"
#include "services/geopolitics/GeopoliticsService.h"
#include "ui/widgets/AutoLoadPane.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QTimer>
#include <cstdio>

namespace {
using namespace fincept;
using namespace fincept::screens;

void settle() {
    QEventLoop loop;
    QTimer::singleShot(120, &loop, &QEventLoop::quit);
    loop.exec();
}

bool has_label(QWidget& screen, const QString& text) {
    for (auto* label : screen.findChildren<QLabel*>())
        if (label->isVisible() && label->text().contains(text))
            return true;
    return false;
}

QComboBox* combo_for(QWidget& screen, const QString& key) {
    for (auto* box : screen.findChildren<QComboBox*>())
        if (box->findData(key) >= 0)
            return box;
    return nullptr;
}

bool wait_for_failure(QWidget& screen) {
    auto* pane = screen.findChild<ui::AutoLoadPane*>();
    QElapsedTimer timer;
    timer.start();
    while (pane && timer.elapsed() < 6000) {
        settle();
        if (pane->state() == ui::AutoLoadPane::State::Failed)
            return true;
    }
    return false;
}

int run() {
    if (QApplication::platformName() != "offscreen" || auth::AuthManager::instance().is_authenticated() ||
        !auth::AuthManager::instance().fincept_api_key().isEmpty())
        return 2;
    int failures = 0;
    auto check = [&](bool ok, const char* description) {
        std::fprintf(stderr, "GEO203 %s %s\n", ok ? "ok" : "FAIL", description);
        failures += !ok;
    };
    auto& language = i18n::LanguageManager::instance();
    auto switch_to = [&](const QString& code) {
        language.set_language(code);
        settle();
    };
    switch_to("zh_CN");
    auto& svc = services::geo::GeopoliticsService::instance();
    GeopoliticsScreen geo;
    geo.restore_state({{"country", "Ukraine"}, {"city", "Kyiv"}, {"map_hidden_categories", QStringList{"crisis"}}});
    geo.show();
    settle();
    svc.categories_loaded({{"sanctions", 7}, {"crisis", 3}}, "fixture");
    auto* category = combo_for(geo, "sanctions");
    if (!category)
        return 3;
    category->setCurrentIndex(category->findData("sanctions"));
    QMetaObject::invokeMethod(&geo, "on_apply_filters");
    check(wait_for_failure(geo) && has_label(geo, "加载失败"), "events failure in Chinese");
    switch_to("en");
    check(has_label(geo, "Could not load") && has_label(geo, "Events could not be loaded:") &&
              has_label(geo, "Waiting for events") && has_label(geo, "ERROR:") && !has_label(geo, "加载失败"),
          "events error, status and waiting labels in English");
    const auto saved = QJsonDocument::fromVariant(geo.save_state()).toJson();
    const auto state = QJsonDocument::fromJson(saved).toVariant().toMap();
    check(state["country"] == "Ukraine" && state["city"] == "Kyiv" && state["category"] == "sanctions",
          "serialized filters use raw ids");
    geo.hide();
    GeopoliticsScreen restored;
    restored.restore_state(state);
    check(combo_for(restored, "sanctions") != nullptr, "category restored before reference data");
    restored.show();
    settle();
    svc.categories_loaded({{"crisis", 3}}, "fixture");
    svc.categories_loaded({{"sanctions", 4}, {"crisis", 3}}, "fixture");
    auto* selected = combo_for(restored, "sanctions");
    switch_to("zh_CN");
    check(selected && selected->currentData() == "sanctions" && selected->currentText() == "制裁 (4)" &&
              restored.save_state()["map_hidden_categories"].toStringList() == QStringList{"crisis"},
          "restored category survives list updates and language change independently of map");
    if (selected) {
        selected->setCurrentIndex(0);
        svc.categories_loaded({{"sanctions", 5}}, "fixture");
        check(selected->currentData().toString().isEmpty(), "explicit All stays selected");
    }
    restored.restore_state({{"country", "Ukraine"}});
    check(selected && selected->currentData().toString().isEmpty(), "legacy state has no category filter");
    restored.hide();

    HDXDataPanel hdx;
    hdx.explore_topic("health");
    hdx.explore_topic(" sanctions ");
    auto* topic = combo_for(hdx, "health");
    check(topic && topic->currentData() == "sanctions" && topic->currentText() == "制裁", "HDX drill-down");
    switch_to("en");
    check(topic && topic->currentData() == "sanctions" && topic->currentText() == "Sanctions", "HDX locale");
    hdx.explore_topic("new topic");
    check(topic && topic->currentData() == "new topic" && topic->currentText() != "Sanctions", "unknown HDX topic");
    hdx.explore_topic("health");
    check(topic && topic->currentData() == "health" && topic->currentText() == "health", "HDX preset reselected");

    switch_to("zh_CN");
    MaritimeScreen marine;
    marine.restore_state({{"min_lat", 30.1}, {"max_lat", 31.1}, {"min_lng", 120.4}, {"max_lng", 122.4}});
    marine.show();
    settle();
    QMetaObject::invokeMethod(&marine, "on_load_vessels");
    check(wait_for_failure(marine) && has_label(marine, "加载失败"), "area failure in Chinese");
    marine.open_section("vessel", "123");
    QMetaObject::invokeMethod(&marine, "on_search_vessel");
    check(has_label(marine, "IMO 编号应为"), "invalid IMO in Chinese");
    switch_to("en");
    check(has_label(marine, "IMO numbers are 7 digits") && has_label(marine, "Could not load") &&
              has_label(marine, "Vessel positions could not be loaded") && !has_label(marine, "加载失败"),
          "invalid IMO and independent area error in English");
    marine.open_section("vessel", "IMO 9344745");
    QMetaObject::invokeMethod(&marine, "on_search_vessel");
    auto* error = marine.findChild<QLabel*>("mtSearchError");
    for (int i = 0; error && !error->isVisible() && i < 40; ++i)
        settle();
    const QString before = error ? error->text() : QString();
    switch_to("zh_CN");
    check(before.startsWith("Error: ") && error->text() == MaritimeScreen::tr("Error: %1").arg(before.mid(7)) &&
              error->text() != before && has_label(marine, "加载失败"), "translated prefix preserves provider error");
    // A language change must never repeat a paid operation or resurrect a stale failure.
    ui::AutoLoadPane pane(ui::AutoLoadPane::Policy::Manual);
    pane.set_content(new QLabel("result", pane.content_parent()));
    quint64 request = 0;
    int runs = 0;
    pane.set_start([&](quint64 id) {
        request = id;
        ++runs;
    });
    pane.show();
    settle();
    pane.run();
    const auto first = request;
    pane.fail_localized(first, [] { return ui::EmptyState::error_spec("provider-203"); });
    switch_to("en");
    check(runs == 1 && has_label(pane, "provider-203") && has_label(pane, "Could not load"),
          "language change does not retry a failed request");
    pane.run();
    pane.fail_localized(first, [] { return ui::EmptyState::error_spec("stale"); });
    pane.deliver(request, QJsonValue(1));
    switch_to("zh_CN");
    check(runs == 2 && pane.has_result() && pane.state() == ui::AutoLoadPane::State::Content &&
              has_label(pane, "result") && !has_label(pane, "provider-203") && !has_label(pane, "stale"),
          "successful retry clears the old error across language changes");
    std::fprintf(stderr, "GEO203 %s\n", failures ? "FAILED" : "PASS");
    return failures ? 1 : 0;
}

void register_test() {
    if (qEnvironmentVariableIsSet("WALK_GEO"))
        QTimer::singleShot(1500, QCoreApplication::instance(), [] { QCoreApplication::exit(run()); });
}
} // namespace
Q_COREAPP_STARTUP_FUNCTION(register_test)
