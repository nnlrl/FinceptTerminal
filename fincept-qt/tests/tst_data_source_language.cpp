// The Chinese catalogue changes UI text, not protocol fields or stored mappings.
#include "services/data_mapping/MappingEngine.h"
#include "services/data_sources/ConnectionProfiles.h"

#include <QTranslator>
#include <QtTest>

namespace ds = fincept::services::datasources;
namespace dm = fincept::services::datamapping;

class TestDataSourceLanguage : public QObject {
    Q_OBJECT

    QTranslator zh_;

  private slots:
    void initTestCase() {
        QVERIFY(zh_.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(QCoreApplication::installTranslator(&zh_));
    }

    void source_status_and_retry() {
        auto key = ds::SourceError::from_json({{"code", "missing_key"}, {"env_key", "FRED_API_KEY"}});
        QCOMPARE(key.title(), QStringLiteral("缺少 FRED_API_KEY"));
        auto failure = ds::error_from_http_status(503, "LocalFeed", {}, "upstream detail");
        QCOMPARE(failure.title(), QStringLiteral("暂时无法连接数据源"));
        QVERIFY(failure.message.contains("upstream detail"));
        QCOMPARE(failure.to_json()["code"].toString(), QStringLiteral("upstream_down"));
        auto limited = ds::error_from_http_status(429, "LocalFeed", "12");
        QCOMPARE(limited.title(), QStringLiteral("请求受限"));
        QCOMPARE(limited.retry_after_s, 12);
        const auto unavailable = ds::type_support("mqtt");
        QVERIFY(!unavailable.supported);
        QVERIFY(unavailable.reason.contains("当前版本"));
        QVERIFY(unavailable.fix.contains("WebSocket"));
        const auto sql = ds::type_support("sqlite");
        QCOMPARE(sql.entity_label, QStringLiteral("表"));
        QCOMPARE(sql.query_label, QStringLiteral("SQL"));
        QCOMPARE(sql.profile, QStringLiteral("sqlite"));
    }

    void mapping_round_trip() {
        dm::MappingSpec mapping;
        mapping.target_schema = "CUSTOM";
        mapping.source.kind = "http";
        mapping.source.http = {{"method", "GET"}, {"auth_type", "API Key"}};
        dm::FieldMapping price;
        price.target = "Close";
        price.type = dm::TargetType::Number;
        price.source = "价格_raw";
        mapping.fields.append(price);

        const auto saved = mapping.to_json();
        const auto reopened = dm::MappingSpec::from_json(saved);
        QCOMPARE(reopened.source.http, mapping.source.http);
        QCOMPARE(reopened.fields.first().source, price.source);
        QCOMPARE(reopened.fields.first().target, price.target);
        QCOMPARE(reopened.fields.first().to_json()["type"].toString(), QStringLiteral("number"));
        const auto input =
            ds::table_from_json_array({QJsonObject{{"价格_raw", "-123.45"}}, QJsonObject{{"价格_raw", "bad"}}});
        const auto preview = dm::apply_mapping(input, reopened);
        QCOMPARE(preview.rows_out, 2);
        QCOMPARE(preview.table.cell(0, 0).toDouble(), -123.45);
        QCOMPARE(preview.error_cells, 1);
        QVERIFY(preview.issues.first().message.contains("数字"));
    }
};

QTEST_GUILESS_MAIN(TestDataSourceLanguage)
#include "tst_data_source_language.moc"
