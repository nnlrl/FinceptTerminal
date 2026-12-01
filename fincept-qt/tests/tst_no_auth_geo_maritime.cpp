#include "core/config/AppConfig.h"
#include "datahub/DataHub.h"
#include "no_auth/Config.h"
#include "no_auth/placeholder/PlaceholderData.h"
#include "screens/dashboard/widgets/MaritimeVesselsWidget.h"
#include "screens/geopolitics/GeopoliticsScreen.h"
#include "screens/maritime/MaritimeScreen.h"
#include "services/geopolitics/GeopoliticsService.h"
#include "services/maritime/MaritimeService.h"
#include "ui/widgets/AutoLoadPane.h"
#include "ui/widgets/WorldMapWidget.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QTcpServer>
#include <QThreadPool>
#include <QTimer>

namespace {

bool wait_for(const std::function<bool()>& predicate, int timeout_ms = 10000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (!predicate() && elapsed.elapsed() < timeout_ms) {
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return predicate();
}

bool check(bool condition, const char* description) {
    qInfo("%s %s", condition ? "PASS" : "FAIL", description);
    return condition;
}

bool visible_label(const QWidget& parent, const QString& text) {
    for (const auto* label : parent.findChildren<QLabel*>()) {
        if (label->isVisible() && label->text() == text)
            return true;
    }
    return false;
}

bool has_badge(const QWidget& parent) {
    return visible_label(parent, QStringLiteral("PLACEHOLDER"));
}

bool test_geo() {
    using namespace fincept;
    using namespace services::geo;

    auto& service = GeopoliticsService::instance();
    service.ensure_registered_with_hub();
    QObject observer;
    EventsPage filtered;
    QVector<UniqueCategory> categories;
    QStringList cities;
    QVector<UniqueCountry> countries;
    QObject::connect(&service, &GeopoliticsService::events_loaded, &observer,
                     [&](const EventsPage& page) { filtered = page; });
    QObject::connect(&service, &GeopoliticsService::countries_loaded, &observer,
                     [&](const QVector<UniqueCountry>& list) { countries = list; });
    QObject::connect(&service, &GeopoliticsService::categories_loaded, &observer,
                     [&](const QVector<UniqueCategory>& list) { categories = list; });
    QObject::connect(&service, &GeopoliticsService::cities_loaded, &observer,
                     [&](const QStringList& list) { cities = list; });
    service.fetch_events(QStringLiteral("Netherlands"));
    bool ok = check(filtered.events.isEmpty() && wait_for([&] { return !filtered.events.isEmpty(); }) &&
                        filtered.events.size() == 1 && filtered.events.front().has_coords &&
                        filtered.events.front().city == QStringLiteral("Rotterdam") &&
                        filtered.events.front().extracted_date.startsWith(QDate::currentDate().toString(Qt::ISODate)) &&
                        placeholder::is_placeholder(filtered.meta.value("source").toString()),
                    "Geo service delivers filtered, dated and geocoded samples asynchronously");
    screens::GeopoliticsScreen screen;
    screen.show();
    ok &= check(wait_for([&] { return has_badge(screen); }),
                "Geo screen automatically loads its event sample and badge");
    ok &= check(wait_for([&] { return !countries.isEmpty() && !categories.isEmpty() && !cities.isEmpty(); }) &&
                    cities.contains(QStringLiteral("Rotterdam")),
                "Geo cold-start country, category and city filters are populated");
    return ok;
}

bool test_maritime() {
    using namespace fincept;
    using namespace services::maritime;
    auto& service = MaritimeService::instance();
    service.ensure_registered_with_hub();

    QTcpServer api;
    if (!check(api.listen(QHostAddress::LocalHost), "Loopback HTTP sentinel is available"))
        return false;
    const QString api_key = QStringLiteral("api/base_url");
    auto& config = AppConfig::instance();
    const QVariant previous_base = config.get(api_key);
    config.set(api_key, QStringLiteral("http://127.0.0.1:%1").arg(api.serverPort()));

    QObject observer;
    QJsonObject health;
    bool health_error = false;
    QObject::connect(&service, &MaritimeService::health_loaded, &observer,
                     [&](QJsonObject payload) { health = payload; });
    QObject::connect(&service, &MaritimeService::error_occurred, &observer,
                     [&](const QString& context, const QString&) { health_error |= context == "health"; });

    screens::MaritimeScreen screen;
    screens::widgets::MaritimeVesselsWidget tile({{"imos", QJsonArray{"9811000"}}});
    screen.show();
    tile.show();
    auto* map = screen.findChild<ui::WorldMapWidget*>();
    auto* pane = screen.findChild<ui::AutoLoadPane*>();
    bool ok = check(map && pane && wait_for([&] { return map->pin_count() == 5 && has_badge(screen); }),
                    "Maritime screen automatically draws five pins in the real map model and shows its badge");
    ok &= check(wait_for([&] { return visible_label(tile, QStringLiteral("Sample North Sea")) && has_badge(tile); }),
                "Dashboard Maritime Vessels shows its sample row and badge");
    ok &= check(health.value("data").toObject().value("mode").toString() == QStringLiteral("no_auth") &&
                    !health_error && visible_label(screen, QStringLiteral("LOCAL DATA")) &&
                    !api.hasPendingConnections(),
                "Maritime health reports local mode and opens no connection to the configured API");
    if (previous_base.isValid())
        config.set(api_key, previous_base);
    else
        config.remove(api_key);
    if (!ok)
        return false;

    VesselsPage area;
    VesselHistoryPage history;
    QObject::connect(&service, &MaritimeService::vessels_loaded, &observer, [&](VesselsPage page) {
        area = std::move(page);
    });
    QObject::connect(&service, &MaritimeService::vessel_history_loaded, &observer, [&](VesselHistoryPage page) {
        history = std::move(page);
    });
    const AreaSearchParams north_sea{51, 53, 3, 5, 0, 1};
    service.search_vessels_by_area(north_sea, true);
    service.get_vessel_history(QStringLiteral("9811000"), true);
    ok &= check(wait_for([&] { return !area.request_key.isEmpty() && !history.history.isEmpty(); }) &&
                    area.vessels.size() == 1 && area.vessels.front().imo == QStringLiteral("9811000") &&
                    history.history.size() == 3 && history.history.front().last_updated > history.history.back().last_updated,
                "Maritime area bounds and history return matching, ordered samples");
    bool replayed = false;
    const bool replay_started = service.load_area_cached(north_sea, &observer, [&](VesselsPage page) {
        replayed = page.vessels.size() == 1 && placeholder::is_placeholder(page.meta.value("source").toString());
    });
    ok &= check(replay_started && !replayed && wait_for([&] { return replayed; }),
                "Area view replay defers delivery and retains sample provenance");

    service.get_multi_vessel_positions({QStringLiteral("9811000"), QStringLiteral("0000000")});
    ok &= check(wait_for([&] { return area.request_key.isEmpty(); }) && area.found_count == 1 &&
                    area.vessels.front().imo == QStringLiteral("9811000") &&
                    area.not_found == QStringList{QStringLiteral("0000000")},
                "Maritime multi-position lookup reports found and missing IMOs");

    const QJsonObject live_vessel{
        {"imo", "9811000"}, {"name", "Live source vessel"}, {"last_pos_latitude", 48.9}, {"last_pos_longitude", "-5.2"}
    };
    const QJsonObject live_meta{{"source", "test-live"}, {"source_name", "Live test source"}};
    placeholder::Reply area_reply;
    placeholder::Reply position_reply;
    QString area_key;
    QString position_key;
    placeholder::register_live("maritime.area", [&](const QString& key, const QObject*, placeholder::Reply reply) {
        area_key = key;
        area_reply = std::move(reply);
    });
    placeholder::register_live("maritime.position", [&](const QString& key, const QObject*, placeholder::Reply reply) {
        position_key = key;
        position_reply = std::move(reply);
    });
    pane->run();
    tile.request_refresh();
    ok &= check(wait_for([&] { return area_reply && position_reply; }) &&
                    area_key.startsWith(QStringLiteral("maritime:area:")) && position_key == QStringLiteral("9811000") &&
                    has_badge(screen) && has_badge(tile) && map->pin_count() == 5,
                "Delayed refresh preserves the visible sample and forwards stable request keys");
    if (area_reply && position_reply) {
        area_reply(QJsonDocument(QJsonObject{{"success", true}, {"meta", live_meta},
                                             {"data", QJsonObject{{"vessels", QJsonArray{live_vessel}}}}}));
        position_reply(QJsonDocument(QJsonObject{{"success", true}, {"meta", live_meta},
                                                 {"data", QJsonObject{{"vessel", live_vessel}}}}));
        ok &= check(wait_for([&] {
                        return map->pin_count() == 1 && !has_badge(screen) && !has_badge(tile) &&
                               visible_label(tile, QStringLiteral("Live source vessel"));
                    }),
                    "Delayed live data replaces the map and dashboard samples and hides both badges");
    }
    placeholder::register_live("maritime.area", {});
    placeholder::register_live("maritime.position", {});
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    if constexpr (!fincept::no_auth::kNoAuth) {
        qCritical("This focused integration test requires FINCEPT_NO_AUTH=ON");
        return 2;
    }
    const bool geo_ok = test_geo();
    const bool maritime_ok = test_maritime();
    QThreadPool::globalInstance()->waitForDone();
    return geo_ok && maritime_ok ? 0 : 1;
}
