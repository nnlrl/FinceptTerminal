#include "trading/OrderLabels.h"
#include "trading/TradingTypes.h"

#include <QTest>
#include <QTranslator>

using namespace fincept::trading;

class EquityOrderLabelsTest : public QObject {
    Q_OBJECT
  private slots:
    void localized_order_keeps_broker_fields() {
        QTranslator translator;
        QVERIFY(translator.load(FINCEPT_ZH_QM));
        QVERIFY(QCoreApplication::installTranslator(&translator));
        UnifiedOrder order;
        order.symbol = "AAPL";
        order.side = OrderSide::Sell;
        order.order_type = OrderType::StopLossLimit;
        order.price = 189.27;
        order.quantity = 13;
        QCOMPARE(order_labels::side(order_side_str(order.side)), "卖出");
        QCOMPARE(order_labels::type(order_type_str(order.order_type)), "止损限价");
        QCOMPARE(order_labels::side("BUY"), "买入");
        QCOMPARE(order_labels::side("SHORT"), "空头");
        QCOMPARE(order_labels::status("partial"), "部分成交");
        QCOMPARE(order_labels::status("Partially Filled"), "部分成交");
        QCOMPARE(order_labels::status("cancelled"), "已撤单");
        QCOMPARE(order_labels::status("pending_replace"), "改单中");
        QCOMPARE(order_labels::status("replaced"), "已改单");
        QCOMPARE(order_labels::status("rejected"), "已拒单");
        QCOMPARE(order_labels::status("filled"), "全部成交");
        QCOMPARE(order_labels::status("NewStatus-v2 "), "NewStatus-v2 ");
        QCOMPARE(order_labels::type("vendorType"), "vendorType");
        QCOMPARE(order_labels::side("vendorSide"), "vendorSide");
        QCOMPARE(QString(order_side_str(order.side)), "sell");
        QCOMPARE(QString(order_type_str(order.order_type)), "stop_loss_limit");
        QCOMPARE(order.price, 189.27);
        QCOMPARE(order.quantity, 13.0);
        QCoreApplication::removeTranslator(&translator);
        QCOMPARE(order_labels::side("BUY"), "BUY");
    }
};

QTEST_GUILESS_MAIN(EquityOrderLabelsTest)
#include "tst_equity_order_labels.moc"
