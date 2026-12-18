#include "screens/fno/FnoChainState.h"
#include "screens/quantlib/QuantLibGuide.h"
#include "screens/quantlib/QuantLibParamForm.h"
#include "screens/surface_analytics/SurfaceCsvImporter.h"

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QTranslator>
#include <QtTest>

class OptionLanguage : public QObject {
    Q_OBJECT
    QTranslator zh;

  private slots:
    void initTestCase() {
        QVERIFY(zh.load(QStringLiteral(FINCEPT_ZH_QM)));
        QVERIFY(qApp->installTranslator(&zh));
    }

    void chain_unavailable() {
        using namespace fincept::screens::fno;
        const auto page = fno_no_chain_spec({}, {}, {}, fincept::ui::LoadingSkeleton::Shape::Chart);
        QCOMPARE(page.primary, QStringLiteral("打开期权链"));
        QVERIFY(page.note.contains(QStringLiteral("延迟")));
        QCOMPARE(fno_us_chain_symbol("^GSPC"), QStringLiteral("SPX"));
    }

    void order_side_and_price() {
        QCOMPARE(QCoreApplication::translate("fincept::screens::fno::LegEditorModel", "SELL"), QStringLiteral("卖出"));
        QCOMPARE(QCoreApplication::translate("fincept::screens::fno::ChainSubTab", "LTP %1 at ticket open")
                     .arg("105.20"),
                 QStringLiteral("打开下单窗口时的最新价 105.20"));
    }

    void calculation_preserves_wire_values() {
        fincept::screens::QuantLibParamForm form;
        form.set_endpoint("pricing/bs/price", R"({"option_type":"call","volatility":0.2})", {}, true);
        auto* choice = form.findChild<QComboBox*>();
        auto* vol = form.findChild<QLineEdit*>();
        QVERIFY(choice && vol);
        QCOMPARE(choice->currentText(), QStringLiteral("看涨"));
        choice->setCurrentIndex(1);
        QCOMPARE(choice->currentText(), QStringLiteral("看跌"));
        vol->setText("25%");
        QJsonObject body;
        QString error;
        QVERIFY(form.body(&body, &error));
        QCOMPARE(body.value("option_type").toString(), QStringLiteral("put"));
        QCOMPARE(body.value("volatility").toDouble(), 0.25);
        vol->setText("bad");
        QVERIFY(!form.body(&body, &error));
        QVERIFY(error.contains("bad") && error.contains("volatility") && error.contains(QStringLiteral("数字")));
    }

    void parameter_labels_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("fontSize");
        QTest::newRow("regular") << 600 << 13;
        QTest::newRow("narrow") << 380 << 16;
    }

    void parameter_labels() {
        QFETCH(int, width);
        QFETCH(int, fontSize);
        fincept::screens::QuantLibParamForm form;
        QFont font = form.font();
        font.setPixelSize(fontSize);
        form.setFont(font);
        form.set_endpoint("pricing/bs/price",
                          R"({"spot":100,"strike":105,"risk_free_rate":0.05,"volatility":0.2,)"
                          R"("time_to_maturity":1.0,"option_type":"call"})", {}, true);
        form.resize(width, 500);
        form.show();
        QCoreApplication::processEvents();
        bool strike = false;
        for (auto* label : form.findChildren<QLabel*>()) {
            if (!label->isVisible())
                continue;
            if (label->text() == QStringLiteral("行权价"))
                strike = true;
            if (label->buddy())
                QVERIFY(label->geometry().right() < label->buddy()->geometry().left());
        }
        QVERIFY(strike);
        QVERIFY(form.width() <= width);
        QJsonObject body;
        QVERIFY(form.peek_body(&body));
        QCOMPARE(body.value("strike").toInt(), 105);
        QCOMPARE(body.value("option_type").toString(), QStringLiteral("call"));
        QVERIFY(qApp->removeTranslator(&zh));
        form.retranslate();
        QJsonObject english;
        QVERIFY(form.peek_body(&english));
        QCOMPARE(english, body);
        QVERIFY(qApp->installTranslator(&zh));
    }

    void csv_contract_and_error() {
        using namespace fincept::surface;
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write("strike,dte,iv\n105,30,23.5\n");
        file.flush();
        std::string error;
        VolatilitySurfaceData surface;
        QVERIFY(load_vol_surface(parse_csv_file(file.fileName(), error), surface, error));
        QCOMPARE(surface.strikes.front(), 105.f);
        QCOMPARE(surface.expirations.front(), 30);
        QCOMPARE(surface.z.front().front(), 23.5f);
        file.write("95,14\n");
        file.flush();
        QVERIFY(parse_csv_file(file.fileName(), error).empty());
        QVERIFY(QString::fromStdString(error).contains(QStringLiteral("第 3 行")));
    }

    void pricing_units() {
        using namespace fincept::screens;
        QCOMPARE(ql_field_label("core/types/money/convert", "rate"), QStringLiteral("汇率"));
        QCOMPARE(ql_field_label("core/distributions/exponential/pdf", "rate"), QStringLiteral("事件强度"));
        QCOMPARE(ql_field_label("core/legs/fixed", "rate"), QStringLiteral("利率"));
        QCOMPARE(ql_field_label("core/ops/forward-rate", "df1"), QStringLiteral("折现因子 1"));
        QCOMPARE(ql_field_label("statistics/distributions/f/pdf", "df1"), QStringLiteral("自由度 1"));
        QCOMPARE(ql_field_label("pricing/bs/price", "SPY_20261218_C105"), QStringLiteral("SPY_20261218_C105"));
    }

    void pricing_guide() {
        using namespace fincept::screens;
        QCOMPARE(ql_endpoint_title("pricing/bs/price"), QStringLiteral("Black-Scholes · 定价"));
        QVERIFY(ql_endpoint_summary("pricing/bs/price").contains(QStringLiteral("欧式期权")));
    }
};

QTEST_MAIN(OptionLanguage)
#include "tst_option_language.moc"
