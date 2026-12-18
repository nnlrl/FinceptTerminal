#include "screens/ma_analytics/MaResultFormat.h"
#include "screens/relationship_map/RelationshipGraphModel.h"
#include "screens/relationship_map/RelationshipMapLabels.h"
#include "services/ma_analytics/MAAnalyticsTypes.h"

#include <QCoreApplication>
#include <QDebug>
#include <QTranslator>

using namespace fincept::relmap;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTranslator catalog;
    if (!catalog.load(QStringLiteral(FINCEPT_ZH_QM)))
        return 2;
    RelationshipData data;
    data.company.ticker = "FUND";
    data.company.quote_type = "ETF";
    data.company.currency = "EUR";
    data.fund.total_assets = 8000000;
    data.fund.holdings = {{"TEST", "Real estate", 0.125}};
    data.fund.sector_weights = {{"realestate", 0.25}};
    const auto en = build_graph_model(data, {});
    app.installTranslator(&catalog);
    if (map_label("buy") != "买入" || map_label("new_status") != "new_status")
        return 1;
    const auto zh = build_graph_model(data, {});
    const auto* sector = zh.node("sector:realestate");
    const auto* holding = zh.node("hold:TEST");
    if (!sector || !holding || !en.node(sector->id) || en.node(sector->id)->label != "Real estate" ||
        sector->label != "房地产" || holding->label != "Real estate" || holding->symbol != "TEST" ||
        holding->value != 1000000 || holding->value_currency != "EUR" || en.edges.size() != zh.edges.size() ||
        zh.edges.isEmpty()) {
        qWarning() << "ETF holding or sector mismatch" << (sector ? sector->label : QString());
        return 1;
    }
    for (int i = 0; i < zh.edges.size(); ++i) {
        if (zh.edges[i].from != en.edges[i].from || zh.edges[i].to != en.edges[i].to)
            return 1;
    }
    const auto modules = fincept::services::ma::all_modules();
    if (modules.last().key != "comparison" || modules.last().label != "交易比较" ||
        QCoreApplication::translate("fincept::screens::MaDealsModel", "VERIFIED") != "已核实" ||
        QCoreApplication::translate("fincept::screens::MaDealsWorkspace", "%n deal(s)", nullptr, 3) != "3 笔交易") {
        qWarning() << "Deal comparison" << modules.last().label;
        return 1;
    }
    if (QCoreApplication::translate("fincept::screens::RelationshipMapScreen", "Edge width = position value") !=
            "连线宽度 = 持仓市值" ||
        QCoreApplication::translate("fincept::relmap::RelationshipGraphScene", "Last transaction: %1 %2")
                .arg("买入", "2026-01-02") != "最近交易为买入（2026-01-02）" ||
        QCoreApplication::translate("fincept::relmap::RelationshipLinkedViews", "Timed out") != "请求超时") {
        qWarning() << "Missing graph labels";
        return 1;
    }
    const QJsonObject deal{{"enterprise_value", 68700000000.0}, {"acquirer_name", "Technology"}};
    const auto options = fincept::screens::ma_fmt::ma_result_options("dcf", deal, "USD");
    const auto result = fincept::ui::result::build(deal, options);
    bool value_found = false;
    bool name_found = false;
    for (const auto& block : result.children) {
        for (const auto& field : block.fields) {
            if (field.key == "enterprise_value" && field.value.toDouble() == 68700000000.0 && field.label == "企业价值")
                value_found = true;
            if (field.key == "acquirer_name" && field.value.toString() == "Technology" && field.label == "收购方")
                name_found = true;
        }
    }
    if (!value_found || !name_found) {
        qWarning() << "Missing localized deal values or incorrect entity name";
        return 1;
    }
    app.removeTranslator(&catalog);
    if (fincept::services::ma::all_modules().last().label != "Deal Comparison" ||
        build_graph_model(data, {}).node("sector:realestate")->label != "Real estate")
        return 1;
    return 0;
}
